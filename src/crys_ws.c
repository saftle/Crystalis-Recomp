/*
 * crys_ws.c - the widescreen feature: a wide canvas on the map.
 *
 * THE MODEL (docs/research.md section 23, from the two public disassemblies)
 *
 * The game is a window onto a location: a grid of 256x240 screens, each
 * 16x15 16x16px metatiles stored as 240 raw bytes in ROM. The camera pans
 * continuously across the grid ($3C-$3F, absolute, clamped by the game to
 * the location rectangle), and the displayed scroll is the clamped camera
 * plus a post-clamp offset ($3A,$3B) latched into $02-$05. The nametable is
 * a circular 32x30 window the game streams through one column/row per tile
 * of travel.
 *
 * So the margin does not need a memory of where the camera has been. The
 * whole location is decoded host-side from ROM bytes -- metatile ids to
 * pattern tiles through the location's tileset tables, with the game's
 * flag-alternative substitution for metatiles < $20 -- cached per location,
 * and rendered from the build-time CHR cache (the location's own banks,
 * applied at decode time) with the frame's captured palette. The margin
 * shows the map on both sides of the window, ahead of the camera included,
 * at the game's absolute coordinates. Outside the location rectangle is
 * solid black: the clip is the fallback, and 1x1 locations need no special
 * case.
 *
 * The centre of the canvas stays the machine's own picture, copied verbatim
 * by the caller. The guest is never touched: the decode reads ROM through
 * the game's banked window inside an isolated scope (which restores the
 * mapper bit-for-bit) and reads RAM with peeks. No guest code runs except
 * the bank-switch helper, and the frame log is byte-identical with the
 * feature on and off.
 *
 * THE GATE. Every frame the decoded world is compared against the machine's
 * own nametable tiles and attribute bits over the playfield window. The
 * machine's streamer lags the camera by a column/row here and there (one
 * queue entry per NMI), so a correct decode mismatches a few percent of
 * cells on the newest frames; a wrong decode (wrong location or tileset)
 * mismatches a fifth or more. The gate threshold sits between those:
 * measured in section 23.7 item 2.
 */
#include "crys_ws.h"
#include "cyc_core.h"
#include "cyc_mod.h"
#include "cyc_render.h"
#include "cyc_video.h"
#include "mod_function_hooks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Location geometry caps: the $6300 screen grid is stride 8, 128 bytes. */
#define CRYS_WS_MAXW 8
#define CRYS_WS_MAXH 16
#define CRYS_WS_MW (CRYS_WS_MAXW * 16)   /* metatiles across: 128 */
#define CRYS_WS_MH (CRYS_WS_MAXH * 15)   /* metatiles down: 240 */


/* Address-space helpers. */
static uint8_t pk(uint16_t a) { return cyc_mod_peek(a); }
static int16_t pk_s16(uint16_t lo) { return (int16_t)(pk(lo) | (pk((uint16_t)(lo + 1)) << 8)); }
static int floor8(int v) { return v >= 0 ? v / 8 : -((-v + 7) / 8); }

/* The decoded location. */
static uint8_t s_mt[CRYS_WS_MH][CRYS_WS_MW];      /* metatile ids, flag-substituted */
static uint8_t s_pat[CRYS_WS_MH * 2][CRYS_WS_MW * 2]; /* pattern tile per 8x8 cell */
static uint8_t s_mattr[CRYS_WS_MH][CRYS_WS_MW];   /* palette bits per metatile */

static int s_valid;          /* the cache holds a decoded location */
static int s_cache_loc = -1;
static int s_W, s_H;         /* screens across/down */
static int s_ext;            /* layout extended-screenset flag */
static uint8_t s_flags[12];  /* $62F0..$62FB snapshot the cache was built with */
static int s_flags_ok;

/* The camera snapshot of the last learned frame. */
static int s_loc = -1;
static int s_loc_age;        /* frames since the location last changed */
static int s_shown_x;        /* displayed scroll, signed px */
static int s_shown_yhi, s_shown_ylo;  /* displayed Y in screen/240 form */
static int s_shown_y;        /* hi*240 + lo */

/* Gate accounting. */
static int s_match_score, s_match_seen;
/* Previous frame's NT tiles, for the streamer-late vs UI-change
 * discriminator in crys_ws_compare_decoded. */
static uint8_t s_prev_nt[1024];
static int s_have_prev_nt;
static int s_ui_cells;

/* Streamer-late test: NT tile equals the decode tile one
 * screen-width behind/ahead (the previous occupant of the slot).
 * Used to clear persisted UI marks: a marked cell whose tile now
 * matches a stale position is lag, not UI (flag-changed stale
 * tiles, measured on a live capture: black bar at the exiting column). */
static int crys_ws_stale_cell(int wx, int wy, uint8_t want)
{
    static const int offs[8][2] = {
        { -32, 0 }, { 32, 0 }, { 0, -30 }, { 0, 30 },
        { -32, -30 }, { -32, 30 }, { 32, -30 }, { 32, 30 },
    };
    for (int k = 0; k < 8; k++) {
        int ax = wx + offs[k][0], ay = wy + offs[k][1];
        if (ax < 0 || ax >= s_W * 32 || ay < 0 || ay >= s_H * 30) continue;
        if (want == s_pat[ay][ax])
            return 1;
    }
    return 0;
}

/* World tiles classified UI (dialog/menu/scene writes): decode
 * paint skips them at every layer (bands included), and
 * keep_native returns the machine's pixels there. Indexed by
 * world tile (wy>>3, wx>>3). Two generations: a mark persists
 * while the cell keeps mismatching (dialog stays marked for its
 * whole duration -- measured on a live capture: dashes from repaint after
 * the opening frame once cells stopped changing), cleared on
 * match. Marks never leak into margins: only cells compared
 * this learn can be marked. */
static uint8_t s_ui_world[2][CRYS_WS_MH * 2][CRYS_WS_MW * 2];
static int s_ui_cur;

/* Bank-switched content (dialog/status bands): the game switches
 * CHR banks mid-frame, so NT tile indices match the decode but the
 * rendered pixels come from another bank. The tile-index gate is
 * blind to it (measured on a live capture: dialog box at bad=14/768 while its
 * edges were eaten by band repaint). Exemption: tile matches the
 * decode but the decode pixel differs from the frame's own
 * background capture -- never repaint those pixels. */
static uint32_t s_bgcap[256 * 240];
static int s_bgcap_ok;
/* Per-NT-slot count of consecutive learns where the tile matched
 * the decode but its rendered pixels differed (bank-switched
 * content or attribute lag). Attribute lag flushes within ~10
 * frames; bank-switched dialog persists. Age > 12 = switched. */
static uint8_t s_bank_age[1024];
static uint32_t crys_ws_pixel_v(int wx, int wy, int *v_out);
/* Bank-switched (dialog) vs attribute-lag: both have tile==decode
 * and pixel!=decode. They differ in pattern VALUE: attr lag keeps
 * the decode pattern with a stale palette quadrant (v equal),
 * bank-switched content has a different pattern (v differs).
 * Reverse-lookup the background pixel's palette index for its v. */
static int crys_ws_bank_ui(long wx, long wy, int off, int y,
                           uint32_t decode_px, int v_dec)
{
    if (off < 8 || off >= 256 || !s_bgcap_ok) return 0;
    /* The top gate tile row is transiently bank-contaminated in
     * stock and decode==native there in steady state, so the
     * exemption must not preserve the contamination there: a screen-
     * boundary crossing renders it from status-band banks for ~3
     * frames (measured on a live capture: white/blue bar at canvas y0-3 after
     * shown_y crossed 1440, gate bad=4 because the NT tiles match).
     * Dialog never reaches the top row (box top is below y8; menus
     * decline the gate). NB the first art column is NOT exempted
     * this way: the dialog box's left border sits at off 12..15, and
     * exempting rel1 painted decode over it (measured live-capture replay,
     * dialog centre diff 109 -> 662px). */
    if ((wy >> 3) == (s_shown_y >> 3)) return 0;
    uint32_t bg = s_bgcap[y * 256 + off];
    if (decode_px == bg) return 0;
    int trow = (int)((wy >> 3) % 30), tcol = (int)((wx >> 3) & 31);
    if (cyc_render_frame_nametable((uint16_t)(0x2000 + trow * 32 + tcol)) !=
        s_pat[wy >> 3][wx >> 3]) return 0;
    if (s_bank_age[trow * 32 + tcol] > 12) return 1;
    (void)v_dec;
    /* Per-tile-row verdict: bank-switched content has a different
     * PATTERN (values mismatch across the row); attribute lag has
     * the decode pattern with a stale palette (values match
     * everywhere). A background pixel counts as pattern-matching
     * if any palette entry with this pixel's decode value has
     * that colour. >=2 mismatching pixels in the row = switched. */
    int mism = 0, cdiff = 0;
    uint32_t bgseen[8], decseen[8];
    int nbg = 0, ndec = 0;
    int tx0 = (int)(wx & ~7L);
    for (int fx = 0; fx < 8; fx++) {
        int px = tx0 + fx;
        int noff = (int)(px - s_shown_x);
        if (noff < 8 || noff >= 256) continue;
        int v = 0;
        uint32_t dc = crys_ws_pixel_v(px, (int)wy, &v);
        uint32_t bgc = s_bgcap[y * 256 + noff];
        int seen = 0;
        for (int i = 0; i < nbg; i++) if (bgseen[i] == bgc) seen = 1;
        if (!seen && nbg < 8) bgseen[nbg++] = bgc;
        seen = 0;
        for (int i = 0; i < ndec; i++) if (decseen[i] == dc) seen = 1;
        if (!seen && ndec < 8) decseen[ndec++] = dc;
        if (dc == bgc) continue;
        cdiff++;
        int ok = 0;
        for (int i = v; i < 32; i += 4)
            if (cyc_render_color(i) == bgc) { ok = 1; break; }
        if (!ok) mism++;
    }
    /* Switched tile: pattern values differ (mism>=2), or a solid
     * fill row (colour differs almost everywhere with at least
     * one pattern mismatch). Attr lag has mism==0 by construction
     * (same pattern, stale palette quadrant). Solid-fill switch:
     * the background row is one flat colour where the decode row
     * is not (dialog blue over grass -- attribute lag keeps the
     * backdrop colour in the row, so its background is never a
     * single colour; measured on a live capture: yellow/red dashes painted
     * over the dialog's left edge on frames before the age test
     * engaged). */
    return mism >= 2 || (mism >= 1 && cdiff >= 6) ||
           (cdiff >= 6 && nbg == 1 && ndec >= 2);
}
/* The location's CHR window, captured at build time with its own banks
 * applied (see crys_ws_build). */
static uint8_t s_chr_cache[0x2000];
static int s_chr_cache_ok;

static uint32_t crys_ws_pixel_v(int wx, int wy, int *v_out)
{
    uint8_t pat = s_pat[wy >> 3][wx >> 3];
    int fy = wy & 7, fx = wx & 7;
    uint16_t chr = (uint16_t)(pat * 16 + fy);
    uint8_t lo = s_chr_cache_ok ? s_chr_cache[chr] : cyc_render_frame_chr(chr);
    uint8_t hi = s_chr_cache_ok ? s_chr_cache[chr + 8]
                                : cyc_render_frame_chr((uint16_t)(chr + 8));
    int bit = 7 - fx;
    int v = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
    if (v_out) *v_out = v;
    if (v == 0) return cyc_render_frame_color(0);
    int attr = s_mattr[wy >> 4][wx >> 4];
    return cyc_render_frame_color(attr * 4 + v);
}
static uint32_t crys_ws_pixel(int wx, int wy)
{
    return crys_ws_pixel_v(wx, wy, NULL);
}
/* Per-edge streamer-late flags from the last gate comparison. */
static int s_edge_dirty[2];   /* [0]=left art column, [1]=right art column */
/* Per-TILE-COLUMN streamer-late flags (relative columns 0..31 of the
 * shown window): the lag can run several columns deep on diagonal
 * movement (row+column queue), so repainting is per-column, not a fixed
 * band width. */
static int s_col_dirty[32];

/* Margin sprite captures (full block below, before the compositor).
 * Keyed persistent records: an object emits on its own cadence (not
 * every frame), so per-frame lists flicker it in and out of the
 * margins. Records keyed by (object, sub-draw, part Y offset) -- object
 * pinned by the $8268 entry hook, the stable identity the sibling uses --
 * persist across emission gaps (age-pruned after 8 frames), and the
 * compositor paints the PREVIOUS learn's snapshot plus any part first
 * captured this learn (see the paint site). */
typedef struct {
    int16_t wx, wy;
    uint8_t tile;
    uint8_t attr;
    uint8_t loc;
    uint8_t key_obj, key_sub, key_y;
    uint8_t synth;      /* synthesised from the record, never emitted */
    uint8_t age;
    uint16_t stamp;     /* learn counter at last capture (paint dedupe) */
} CrysWsPart;
#define CRYS_WS_MAXPARTS 256
static CrysWsPart s_recs[CRYS_WS_MAXPARTS];
static int s_recs_n;
static CrysWsPart s_snap[2][CRYS_WS_MAXPARTS];
static int s_snap_n[2];
static int s_sprites_on;
static uint16_t s_spr_stamp;      /* learn counter, for paint dedupe */
static uint8_t s_cur_obj = 64;    /* 64 = discard bin (entry hook pins it) */
static uint8_t s_cur_sub;
static uint8_t s_obj_sub[64];     /* per-object sub-draw counter, reset per frame */
/* Synthesised parts for objects the game has never emitted this
 * location (see crys_ws_synth_parts): rebuilt from the live record
 * every learn, placed from the record's world position. */
static CrysWsPart s_synth[CRYS_WS_MAXPARTS];
static int s_synth_n;
/* Pixels the sprite paint actually wrote this composite, by native
 * (off, y). The host's native copy must not erase them: a part the
 * machine culled (viewport edge, emission cadence, caller window)
 * sits in a centre tile column the gate did not flag, and the copy
 * overwrote it on every such frame -- parts flashed in and out with
 * the dirty-column cadence instead of showing continuously
 * (measured on a live capture: eyeball parts at off 56..91 visible only on
 * frames 2901/2905/2909). Cleared at every composite entry. */
static uint8_t s_spr_painted[240 * 256];

long crys_ws_conflicts;
int crys_ws_map_rows = 192;

void crys_ws_world_reset(void)
{
    s_valid = 0;
    s_flags_ok = 0;
    s_loc = -1;
    s_loc_age = 0;
    s_match_score = s_match_seen = 0;
}

/* ------------------------------------------------------------------ *
 * Reading the location out of the ROM
 * ------------------------------------------------------------------ */

/* Switch the 16K slot at $8000 inside the current isolated scope. */
static void ws_bank16(int bank)
{
    CycModRegs regs;
    cyc_mod_regs(&regs);
    regs.a = (uint8_t)bank;
    (void)cyc_mod_call(0xC40E, &regs);
}

static uint8_t s_tab[4][256];
static uint8_t s_atab[64];
static uint8_t s_alt[32];

/* Decode location `loc` under the flag snapshot `flags` ($62F0, 12 bytes).
 * Runs inside one isolated scope: the bank switches it makes are restored
 * bit-for-bit when the scope ends. Returns nonzero on success.
 *
 * `dims` is the machine's $62FC/$62FD snapshot: the build ABORTS (leaving
 * the previous cache intact) while they still hold the previous location's
 * dimensions. $6C flips to the new location at the exit trigger, before
 * fade-out; ChangeLocation only loads the new dims/graphics afterwards.
 * Painting the new decode during that window renders new tiles through
 * the old CHR banks at the old scroll — measured as repeated
 * padding-screen textures in the margins (research section 23.8). */
static int crys_ws_build(int loc, const uint8_t *flags, const uint8_t *dims)
{
    if (loc == 0x5F) return 0;                 /* Dyna: bypasses the system */
    if (!cyc_mod_isolate_begin()) {
        if (getenv("CRYS_WS_BUILD_TRACE")) fprintf(stderr, "BUILD loc=%d isolate_begin failed\n", loc);
        return 0;
    }

    int cur_bank = -1;
    /* MapData pointer table at file $14300 (bank 5 + $300): word per location. */
    ws_bank16(5); cur_bank = 5;
    uint16_t rec = (uint16_t)(pk((uint16_t)(0x8300 + 2 * loc)) |
                              (pk((uint16_t)(0x8301 + 2 * loc)) << 8));
    uint16_t lay = (uint16_t)(pk(rec) | (pk((uint16_t)(rec + 1)) << 8));
    uint16_t gfx = (uint16_t)(pk((uint16_t)(rec + 2)) | (pk((uint16_t)(rec + 3)) << 8));

    int W = pk((uint16_t)(lay + 1)) + 1;
    int H = pk((uint16_t)(lay + 2)) + 1;
    int ext = pk((uint16_t)(lay + 4));
    int tileset = (pk((uint16_t)(gfx + 3)) & 0x3C) >> 2;
    /* The location's own CHR banks (Graphics bytes 5,6 -> $7F0/$7F1),
     * read now while bank 5 is mapped. The pattern cache is captured
     * with these applied (below), NOT from whatever banks the machine
     * happens to have live at present/learn time: the game switches
     * banks per band/frame, and following the live switch renders
     * some tiles from the wrong bank for a few frames (measured:
     * a door tile reading as wall pattern mid-crossing). */
    uint8_t gfx_chr0 = pk((uint16_t)(gfx + 5));
    uint8_t gfx_chr1 = pk((uint16_t)(gfx + 6));
    if (getenv("CRYS_WS_BUILD_TRACE"))
        fprintf(stderr, "BUILD loc=%d rec=$%04X lay=$%04X gfx=$%04X W=%d H=%d ext=%d ts=%d dimsRam=%d,%d\n",
                loc, rec, lay, gfx, W, H, ext, tileset, dims[0], dims[1]);
    /* ChangeLocation has not loaded this location yet (dims still the
     * previous location's): abort, keep painting the previous cache. */
    if (W - 1 != dims[0] || H - 1 != dims[1]) {
        cyc_mod_isolate_end();
        return 0;
    }
    /* Screen ids now, while bank 5 is still mapped: `lay` is a bank-5
     * address and means nothing after the next switch. */
    uint8_t ids[CRYS_WS_MAXW * CRYS_WS_MAXH];
    int nids = (W >= 1 && W <= CRYS_WS_MAXW && H >= 1 && H <= CRYS_WS_MAXH) ? W * H : 0;
    for (int i = 0; i < nids; i++)
        ids[i] = pk((uint16_t)(lay + 5 + i));
    if (W < 1 || W > CRYS_WS_MAXW || H < 1 || H > CRYS_WS_MAXH) {
        cyc_mod_isolate_end();
        return 0;
    }

    /* Tileset tables, bank 4: corners ($10000), attributes ($13000),
     * flag alternatives ($13E00). */
    ws_bank16(4); cur_bank = 4;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 256; i++)
            s_tab[k][i] = pk((uint16_t)(0x8000 + tileset * 0x400 + k * 0x100 + i));
    for (int i = 0; i < 64; i++)
        s_atab[i] = pk((uint16_t)(0x8000 + 0x3000 + tileset * 0x40 + i));
    for (int i = 0; i < 32; i++)
        s_alt[i] = pk((uint16_t)(0x8000 + 0x3E00 + tileset * 0x20 + i));

    /* Screen metatile blocks. Declined for extended-flag (shop) locations:
     * their screen ids live in a different file range. */
    if (ext & 0x80) {
        cyc_mod_isolate_end();
        return 0;
    }
    for (int r = 0; r < H; r++) {
        for (int c = 0; c < W; c++) {
            int sid = ids[r * W + c];
            int bank = sid >> 6;
            uint16_t base = (uint16_t)(0x8000 + (sid & 63) * 0x100);
            if (bank != cur_bank) { ws_bank16(bank); cur_bank = bank; }
            for (int i = 0; i < 240; i++)
                s_mt[r * 15 + i / 16][c * 16 + i % 16] = pk((uint16_t)(base + i));
        }
    }

    /* Capture this location's CHR window with ITS banks applied:
     * poke the shadow table from Graphics, run SelectCHRRomBanks
     * ($F883), copy the 8KB pattern window out. Still inside the
     * build scope, so the machine is restored afterwards. */
    cyc_mod_poke(0x07F0, gfx_chr0);
    cyc_mod_poke(0x07F1, gfx_chr1);
    {
        CycModRegs regs;
        cyc_mod_regs(&regs);
        if (cyc_mod_call(0xF883, &regs)) {
            for (int i = 0; i < 0x2000; i++) s_chr_cache[i] = cyc_render_chr((uint16_t)i);
            s_chr_cache_ok = 1;
        }
    }
    cyc_mod_isolate_end();

    /* Flag-alternative substitution: metatiles < $20 on a flagged screen
     * (padded $6300 index r*8+c, bit in $62F0) take the alternate pattern. */
    for (int r = 0; r < H; r++) {
        for (int c = 0; c < W; c++) {
            int idx = r * 8 + c;
            if (!((flags[idx >> 3] >> (idx & 7)) & 1)) continue;
            for (int my = r * 15; my < r * 15 + 15; my++)
                for (int mx = c * 16; mx < c * 16 + 16; mx++)
                    if (s_mt[my][mx] < 0x20) s_mt[my][mx] = s_alt[s_mt[my][mx]];
        }
    }

    /* Pattern grid + per-metatile attribute bits. */
    for (int my = 0; my < H * 15; my++) {
        for (int mx = 0; mx < W * 16; mx++) {
            uint8_t mid = s_mt[my][mx];
            s_pat[my * 2][mx * 2] = s_tab[0][mid];
            s_pat[my * 2][mx * 2 + 1] = s_tab[1][mid];
            s_pat[my * 2 + 1][mx * 2] = s_tab[2][mid];
            s_pat[my * 2 + 1][mx * 2 + 1] = s_tab[3][mid];
            s_mattr[my][mx] = (uint8_t)((s_atab[mid >> 2] >> (2 * (mid & 3))) & 3);
        }
    }

    s_W = W; s_H = H; s_ext = ext;
    memcpy(s_flags, flags, sizeof s_flags);
    s_flags_ok = 1;
    s_cache_loc = loc;
    s_valid = 1;
    return 1;
}

/* ------------------------------------------------------------------ *
 * The camera
 * ------------------------------------------------------------------ */

/* Every playfield row is a map row (rows below the IRQ wrap seam report
 * a different accessor scroll X, but the pages alias and the content is
 * the same world continuation, shownY+y — research section 23.5/23.8).
 * The status band (rows >= crys_ws_map_rows) is the machine's own there
 * in native cols, but the WORLD continues beside it: margins on status
 * rows paint the decoded world at shownY+y, clipped to the rectangle,
 * so the status bar sits in a continuing landscape instead of backdrop
 * (the modern-HUD look). Canvas rows 224-225 stay solid black in the
 * margins on every frame: the ws_* diagnostic tools read the presented
 * frame's bottom-left area as their backdrop reference, and that pixel
 * must stay the same colour as every other outside-rectangle area
 * (solid black) for them to work. */

/* THE GATE COMPARISON. The decoded location against the machine's own
 * nametable tiles and attribute bits, over the 24 playfield tile rows the
 * picture shows at the displayed scroll. Made before any fill would occur,
 * against the frame's own captured state. */
static void crys_ws_compare_decoded(void)
{
    int score = 0, n = 0;
    int stx = floor8(s_shown_x);
    int sty = s_shown_y >> 3;
    s_edge_dirty[0] = s_edge_dirty[1] = 0;
    memset(s_col_dirty, 0, sizeof s_col_dirty);
    s_ui_cells = 0;
    s_ui_cur ^= 1;
    memset(s_ui_world[s_ui_cur], 0, sizeof s_ui_world[s_ui_cur]);
    if (!s_valid) {
        s_match_score = 0; s_match_seen = 0;
        for (int i = 0; i < 1024; i++)
            s_prev_nt[i] = cyc_render_frame_nametable((uint16_t)(0x2000 + i));
        s_have_prev_nt = 1;
        return;
    }
    for (int wy = sty; wy < sty + 24; wy++) {
        if (wy < 0 || wy >= s_H * 30) continue;
        int nt_row = wy % 30;
        for (int wx = stx; wx < stx + 32; wx++) {
            if (wx < 0 || wx >= s_W * 32) continue;
            int nt_col = wx & 31;
            uint8_t want = cyc_render_frame_nametable(
                (uint16_t)(0x2000 + nt_row * 32 + nt_col));
            uint8_t abyte = cyc_render_frame_nametable((uint16_t)(
                0x23C0 + (nt_row >> 2) * 8 + (nt_col >> 2)));
            int shift = (((nt_row & 2) << 1) | (nt_col & 2));
            int want_attr = (abyte >> shift) & 3;
            n++;
            if (want == s_pat[wy][wx] && want_attr == s_mattr[wy >> 1][wx >> 1]) {
                score++;
                /* Matched tile: track pixel-level divergence for the
                 * bank-switch age test (centre pixel of the tile). */
                {
                    int px = wx * 8 + 4, py = wy * 8 + 4;
                    int noff = px - s_shown_x, nrow = py - s_shown_y;
                    if (s_bgcap_ok && noff >= 8 && noff < 256 &&
                        nrow >= 0 && nrow < 240 &&
                        crys_ws_pixel(px, py) != s_bgcap[nrow * 256 + noff]) {
                        if (s_bank_age[nt_row * 32 + nt_col] < 255)
                            s_bank_age[nt_row * 32 + nt_col]++;
                    } else {
                        s_bank_age[nt_row * 32 + nt_col] = 0;
                    }
                }
            } else if (want != s_pat[wy][wx] &&
                       s_have_prev_nt &&
                       (want != s_prev_nt[nt_row * 32 + nt_col] ||
                        (s_ui_world[1 - s_ui_cur][wy][wx] &&
                         !crys_ws_stale_cell(wx, wy, want)))) {
                /* Game UI (dialog box, menu, scene change): the game
                 * rewrote this cell, or its tile matches the decode
                 * nowhere nearby. Never streamer lag -- mark the
                 * world tile so no paint layer (bands included)
                 * touches it, and count toward declining the frame
                 * (measured live captures: dialog boxes eaten by
                 * dirty-col and edge-band repaint). Attr-only
                 * mismatches (tile == decode) are staging lag and
                 * fall through to the streamer branch below. */
                s_ui_cells++;
                if (getenv("CRYS_WS_SYN_TRACE") && wx == 16 && wy == 32)
                    fprintf(stderr, "UIMARK tile32,16 want=%02X prev=%02X pat=%02X attr=%d wantattr=%d prevmarked=%d\n",
                            want, s_prev_nt[nt_row * 32 + nt_col], s_pat[wy][wx],
                            s_mattr[wy >> 1][wx >> 1], want_attr,
                            s_ui_world[1 - s_ui_cur][wy][wx]);
                s_ui_world[s_ui_cur][wy][wx] = 1;
                s_bank_age[nt_row * 32 + nt_col] = 0;
            } else {
                /* Entering-edge art columns: native cols 8..15 live at
                 * world tile stx+1, cols 248..255 at stx+31. A mismatch
                 * there (tile OR attribute -- the attr staging lags the
                 * same way, sustained) is the streamer a frame late --
                 * the flicker the redraw-edges option paints over, per
                 * edge. The repainted region is TWO tile columns wide
                 * (see the compositor): an attribute byte covers 2x2
                 * tiles, so repainting one column would split a tile
                 * pair across correct/stale palettes (half a door the
                 * wrong colour). */
                if (wx == stx + 1 || wx == stx + 2) s_edge_dirty[0] = 1;
                else if (wx == stx + 30 || wx == stx + 31) s_edge_dirty[1] = 1;
                if (wx >= stx && wx < stx + 32) s_col_dirty[wx - stx] = 1;
                s_bank_age[nt_row * 32 + nt_col] = 0;
            }
        }
    }
    s_match_seen = n;
    s_match_score = score;
    crys_ws_conflicts += (n - score);
    for (int i = 0; i < 1024; i++)
        s_prev_nt[i] = cyc_render_frame_nametable((uint16_t)(0x2000 + i));
    s_have_prev_nt = 1;
}

/* ------------------------------------------------------------------ *
 * Synthesised margin sprites for never-emitted objects
 * ------------------------------------------------------------------ *
 *
 * The game only emits an object its display list contains, and an
 * object far from the camera may go unemitted for minutes (measured
 * live capture: the woman in red at world x~240, camera at shown_x 257 --
 * zero emissions, zero OAM entries, until the pan brought her into
 * activation range at stamp 159). Emission capture can never show
 * her before that, yet she is inside the wide canvas from entry.
 * The sibling model places parts from the display RECORD every
 * frame; the record exists whether or not the object emitted. What
 * the record does not hold is the part quads -- those are decoded
 * here from the metasprite table by replicating DrawMetasprite's
 * own selection arithmetic (verified quad-for-quad against her
 * first emission: table 1, version 0, all six parts).
 *
 * Placement is from the world record ($70/$90, $B0/$D0, stride 1
 * per object) with the caller's Y-borrow correction (see the emit
 * site), so synthesised parts track the object as it moves and
 * hand off to captured parts without a jump.
 * Captured parts always win per object: this only fills objects
 * with no captured record this location. */
static void crys_ws_synth_emit(int obj, int second, int recx, int recy,
                               int id_eff, uint8_t fl, int *remaining)
{
    uint16_t tbl = (id_eff & 0x80) ? 0x855C : 0x845C;
    int idx = id_eff & 0x7F;
    uint16_t ptr = (uint16_t)(pk((uint16_t)(tbl + idx * 2)) |
                              (pk((uint16_t)(tbl + idx * 2 + 1)) << 8));
    uint8_t countb = pk(ptr);
    if (!countb) { *remaining = 0; return; }
    int flip = 0;
    if (countb & 0x80) {
        ptr = (uint16_t)(pk((uint16_t)(ptr + 1)) |
                         (pk((uint16_t)(ptr + 2)) << 8));
        flip = 1;
        countb = pk(ptr);
        if (!countb) { *remaining = 0; return; }
    }
    int count = countb & 0x7F;
    uint8_t mask = pk((uint16_t)(ptr + 1));
    int step = pk((uint16_t)(0x4E0 + obj));
    int version = (step >> 3) & mask;
    uint16_t base = (uint16_t)(ptr + 2 + version * count * 4);
    uint8_t p19 = (fl & 0x10) ? 0x20 : 0x00;
    uint8_t p1a = (uint8_t)(pk((uint16_t)(0x320 + obj)) +
                            ((fl & 0x20) ? 0x40 : 0x00));
    int done = 0;
    for (int k = 0; k < count; k++) {
        uint16_t qa = (uint16_t)(base + k * 4);
        uint8_t dxb = pk(qa);
        if (dxb == 0x80) break;
        uint8_t dyb = pk((uint16_t)(qa + 1));
        uint8_t atb = pk((uint16_t)(qa + 2));
        uint8_t patb = pk((uint16_t)(qa + 3));
        uint8_t attr = (uint8_t)(atb | p19);
        if (flip) attr = (uint8_t)(attr ^ 0x40);
        if ((attr & 0x04) && (fl & 0x40)) break;  /* early exit: part dropped */
        if (s_synth_n >= CRYS_WS_MAXPARTS) break;
        CrysWsPart *p = &s_synth[s_synth_n++];
        int dxs = (int8_t)dxb;
        /* Placement from the world record, replicating the caller's
         * $12/$13 derivation: screen Y = recY - showny, but the
         * caller's low-byte subtraction drops an extra 16 when it
         * borrows (recYlo < shownylo) -- measured over 1,390
         * emissions: deltaY = 16 in exactly the borrow cases, 0
         * otherwise; X has no such quirk. Without the correction a
         * synthesised object sits 16px low and jumps at the
         * captured handoff (measured on a live capture, obj16). */
        p->wx = (int16_t)(recx + (flip ? -dxs - 9 : dxs));
        /* The caller's screen-Y derivation, replicating it exactly:
         * $13 = recYlo - $04lo (256-based byte subtraction) minus
         * 16 more on borrow (SBC #$0F), while the scroll value is
         * 240-based -- so captured world Y = recY + dy - 16*$05
         * - 16*borrow, evaluated with the WORKING $04/$05 at learn
         * (what the next emission's caller will subtract; the latch
         * toggles frames early/late). Verified over 13,291 captured
         * parts: exact for every non-player object (player off by
         * 3 at deep-south scroll, pre-emission frames only). */
        p->wy = (int16_t)(recy + (int8_t)dyb - 16 * pk(0x05) -
                          (((recy & 0xFF) < pk(0x04)) ? 16 : 0));
        p->tile = (uint8_t)(patb + p1a);
        p->attr = attr;
        p->loc = (uint8_t)s_loc;
        p->synth = 1;
        p->key_obj = (uint8_t)obj;
        p->key_sub = (uint8_t)second;
        p->key_y = (uint8_t)(2 + k * 4);
        p->age = 0;
        p->stamp = s_spr_stamp;
        if (getenv("CRYS_WS_SYN_TRACE"))
            fprintf(stderr, "  part k=%d wx=%d wy=%d tile=%02X attr=%02X\n",
                    k, p->wx, p->wy, p->tile, p->attr);
        done++;
    }
    *remaining = count - done;
}

static void crys_ws_synth_parts(void)
{
    s_synth_n = 0;
    if (!s_sprites_on || s_loc < 0) return;
    int cand[32], ncand = 0;
    for (int o = 0; o < 32; o++) {
        int captured = 0;
        for (int i = 0; i < s_recs_n; i++)
            if (s_recs[i].key_obj == o) { captured = 1; break; }
        if (captured) continue;
        uint8_t id = pk((uint16_t)(0x300 + o));
        if (!id) continue;
        int recx = pk((uint16_t)(0x70 + o)) | (pk((uint16_t)(0x90 + o)) << 8);
        int recy = pk((uint16_t)(0xB0 + o)) | (pk((uint16_t)(0xD0 + o)) << 8);
        if (getenv("CRYS_WS_SYN_TRACE"))
            fprintf(stderr, "CAND obj=%d id=%d rec=(%d,%d) r340=%02X r4E0=%02X r3A0=%02X r460=%02X\n",
                    o, id, recx, recy, pk((uint16_t)(0x340 + o)),
                    pk((uint16_t)(0x4E0 + o)), pk((uint16_t)(0x3A0 + o)),
                    pk((uint16_t)(0x460 + o)));
        int wlim = s_valid ? s_W * 256 + 256 : 4096;
        int hlim = s_valid ? s_H * 240 + 256 : 4096;
        if (recx < -256 || recx > wlim || recy < -256 || recy > hlim) continue;
        cand[ncand++] = o;
    }
    if (!ncand) return;
    if (!cyc_mod_isolate_begin()) return;
    ws_bank16(14);
    for (int ci = 0; ci < ncand; ci++) {
        int o = cand[ci];
        uint8_t fl = pk((uint16_t)(0x380 + o));
        int recx = pk((uint16_t)(0x70 + o)) | (pk((uint16_t)(0x90 + o)) << 8);
        int recy = pk((uint16_t)(0xB0 + o)) | (pk((uint16_t)(0xD0 + o)) << 8);
        int id_eff = pk((uint16_t)(0x300 + o));
        if (!(fl & 0x01)) id_eff += pk((uint16_t)(0x360 + o));
        if (getenv("CRYS_WS_SYN_TRACE"))
            fprintf(stderr, "SYN obj=%d id=%d fl=%02X rec=(%d,%d) chosen=%d "
                    "r340=%02X r3A0=%02X r3C0=%02X r3E0=%02X r400=%02X "
                    "r420=%02X r440=%02X r460=%02X r480=%02X r4A0=%02X "
                    "r4C0=%02X r4E0=%02X r500=%02X r520=%02X r540=%02X r560=%02X\n",
                    o, pk((uint16_t)(0x300 + o)), fl, recx, recy, id_eff,
                    pk((uint16_t)(0x340 + o)), pk((uint16_t)(0x3A0 + o)),
                    pk((uint16_t)(0x3C0 + o)), pk((uint16_t)(0x3E0 + o)),
                    pk((uint16_t)(0x400 + o)), pk((uint16_t)(0x420 + o)),
                    pk((uint16_t)(0x440 + o)), pk((uint16_t)(0x460 + o)),
                    pk((uint16_t)(0x480 + o)), pk((uint16_t)(0x4A0 + o)),
                    pk((uint16_t)(0x4C0 + o)), pk((uint16_t)(0x4E0 + o)),
                    pk((uint16_t)(0x500 + o)), pk((uint16_t)(0x520 + o)),
                    pk((uint16_t)(0x540 + o)), pk((uint16_t)(0x560 + o)));
        /* Inactive-slot gate (full-empty record): the static eyeball
         * slots 19-25 read $340==00 AND $4E0==FF AND every other
         * sampled record byte zero on all 1,802 learns of two replay
         * dumps, while every active or moving object (0,1,3,13,14,
         * 15,16,17,18) reads $340 02/06. $340 alone is NOT the gate:
         * a real enemy's record can be populated with $340 still 0
         * before activation, and gating on it alone popped such an
         * enemy into the margin only at activation (measured
         * live capture: slime absent from the east margin until f3871,
         * mid-margin, gate otherwise healthy). Garbage slots fail
         * the bounds check above instead. Captured paint unaffected. */
        if (!pk((uint16_t)(0x340 + o)) && pk((uint16_t)(0x4E0 + o)) == 0xFF &&
            !pk((uint16_t)(0x3A0 + o)) && !pk((uint16_t)(0x460 + o)) &&
            !pk((uint16_t)(0x480 + o)) && !pk((uint16_t)(0x4A0 + o)))
            continue;
        int remaining = 0;
        crys_ws_synth_emit(o, 0, recx, recy, id_eff, fl, &remaining);
        if (remaining & 0x04) {
            uint8_t fl2 = (uint8_t)((fl & ~0x20) | 0x01);
            int id2 = pk((uint16_t)(0x580 + o));
            crys_ws_synth_emit(o, 1, recx, recy, id2, fl2, &remaining);
        }
    }
    cyc_mod_isolate_end();
}

/* (CHR cache capture: initialised inside crys_ws_build with the
 * location's own banks applied. Never refreshed from the frame
 * capture -- see crys_ws_learn.) */

void crys_ws_learn(void)
{
    int loc = pk(0x6C);
    /* The scroll the just-drawn picture used is the NMI latch at
     * $07D8-$07DB, refreshed from $02-$05 in the NMI. By frame-end,
     * MainScroll has usually already advanced $02-$05 to the NEXT frame's
     * scroll (measured: on moving frames $07D8 still holds the previous
     * $02-$05 on 141 of 869 Leaf frames) — aligning margins to $02-$05
     * shifts them by the camera's per-frame delta and tears the seams. */
    int shown_x = pk_s16(0x07D8);
    int shown_yhi = pk(0x07DB), shown_ylo = pk(0x07DA);
    /* LATCH RACE REPAIR. The invariant (measured 299/299 frames on the
     * recorded vector, headless) is latch(F) == working(F-1): the NMI
     * latches $02-$05 into $07D8-$07DB for the frame being drawn. In a
     * live windowed session the frame-end snapshot occasionally runs
     * AFTER the next frame's NMI has already rewritten the latch (or
     * mid-rewrite, torn). Pick per axis: latch==prev working -> latch
     * (normal); latch==current working -> prev (late snapshot: the
     * latch already holds the NEXT picture's scroll); latch within
     * 4px of prev -> latch (prev stored was the torn one -- the old
     * unconditional override misfired exactly there, measured on a live capture:
     * every margin off by 1px for one frame at 3057); else prev. */
    {
        static int have_prev, prev_wx, prev_wy;
        int wx = pk_s16(0x02);
        int wy = pk(0x05) * 240 + pk(0x04);
        int latch_y = shown_yhi * 240 + shown_ylo;
        int latch_x = shown_x;
        if (have_prev) {
            if (shown_x != prev_wx && shown_x != wx &&
                abs(shown_x - prev_wx) > 4)
                shown_x = prev_wx;
            else if (shown_x == wx && shown_x != prev_wx)
                shown_x = prev_wx;
            if (latch_y != prev_wy && latch_y != wy &&
                abs(latch_y - prev_wy) > 4) {
                shown_ylo = prev_wy % 240;
                shown_yhi = prev_wy / 240;
            } else if (latch_y == wy && latch_y != prev_wy) {
                shown_ylo = prev_wy % 240;
                shown_yhi = prev_wy / 240;
            }
            /* PIXEL-AGREEMENT TIE-BREAK. The value rules above cannot
             * distinguish a torn latch within 4px of prev from a
             * torn stored-prev (both occur live: margins off 1px one
             * frame -- live capture -- vs every sprite doubled one frame --
             * f2900/f3058, where the torn pick also shears the
             * stripe boundary). Score the candidates (rule pick,
             * prev working, raw latch) by decode-vs-background pixel
             * agreement over the playfield window and take the best
             * alignment when it beats the rule pick clearly; the
             * frame capture is timing-safe (recorded during the
             * frame), unlike the register reads. Only with a valid
             * decode of THIS location; ties keep the rule pick. */
            if ((latch_x != prev_wx || latch_y != prev_wy) &&
                s_valid && s_cache_loc == loc &&
                cyc_render_background(s_bgcap)) {
                s_bgcap_ok = 1;
                int def_y = shown_yhi * 240 + shown_ylo;
                /* All four axis combinations: the rule pick chooses
                 * per axis independently, so the true alignment can
                 * be (prev_x, latch_y) -- a combination the three
                 * whole-pair candidates cannot represent. Sample
                 * densely (step 3): step-8 sampling aliases on the
                 * 8px-periodic brick/grass textures and ties. */
                int xs[2] = { prev_wx, latch_x }, ys[2] = { prev_wy, latch_y };
                int defxi = (shown_x == latch_x && latch_x != prev_wx) ? 1 : 0;
                int defyi = (def_y == latch_y && latch_y != prev_wy) ? 1 : 0;
                int scores[2][2] = { { 0, 0 }, { 0, 0 } }, total = 0;
                for (int xi = 0; xi < 2; xi++)
                    for (int yi = 0; yi < 2; yi++) {
                        int cx = xs[xi], cy = ys[yi];
                        int sc = 0, tot = 0;
                        for (int y = 2; y < 192; y += 3)
                            for (int off = 10; off < 248; off += 3) {
                                int wx2 = cx + off, wy2 = cy + y;
                                if (wx2 < 0 || wx2 >= s_W * 256 ||
                                    wy2 < 0 || wy2 >= s_H * 240)
                                    continue;
                                tot++;
                                if (crys_ws_pixel(wx2, wy2) ==
                                    s_bgcap[y * 256 + off])
                                    sc++;
                            }
                        scores[xi][yi] = sc;
                        if (tot > total) total = tot;
                    }
                int bx = defxi, by = defyi;
                for (int xi = 0; xi < 2; xi++)
                    for (int yi = 0; yi < 2; yi++)
                        if (scores[xi][yi] > scores[bx][by]) { bx = xi; by = yi; }
                if (getenv("CRYS_WS_SYN_TRACE") &&
                    (latch_x != prev_wx || latch_y != prev_wy))
                    fprintf(stderr, "LATCHSCORE def=(%d,%d) prev=(%d,%d) latch=(%d,%d) "
                            "sc00=%d sc01=%d sc10=%d sc11=%d tot=%d pick=(%d,%d)\n",
                            shown_x, def_y, prev_wx, prev_wy, latch_x, latch_y,
                            scores[0][0], scores[0][1], scores[1][0], scores[1][1],
                            total, xs[bx], ys[by]);
                if ((bx != defxi || by != defyi) && total >= 50 &&
                    scores[bx][by] - scores[defxi][defyi] > total / 10) {
                    shown_x = xs[bx];
                    shown_ylo = ys[by] % 240;
                    shown_yhi = ys[by] / 240;
                }
            }
        }
        prev_wx = wx; prev_wy = wy;
        have_prev = 1;
    }
    if (shown_ylo >= 240) {        /* defensive: the adders keep it < 240 */
        shown_yhi += shown_ylo / 240;
        shown_ylo %= 240;
    }
    uint8_t flags[12];
    for (int i = 0; i < 12; i++) flags[i] = pk((uint16_t)(0x62F0 + i));

    int loc_changed = (loc != s_loc);
    if (loc_changed) {
        s_loc = loc;
        s_loc_age = 0;
        /* s_valid deliberately survives: during fade-out the previous
         * location's cache is still the correct thing to paint (the
         * build aborts until the machine's dims catch up, see
         * crys_ws_build). */
    } else {
        s_loc_age++;
    }
    s_shown_x = shown_x;
    s_shown_yhi = shown_yhi;
    s_shown_ylo = shown_ylo;
    s_shown_y = shown_yhi * 240 + shown_ylo;

    /* Age sprite records and snapshot for painting (see the
     * margin-sprites block): paint uses the PREVIOUS learn's snapshot
     * plus any part first captured this learn. Records persist across
     * emission gaps; age > 8 drops. A location change invalidates
     * everything (CHR context changed). */
    s_spr_stamp++;
    if (loc_changed) {
        s_recs_n = 0;
        s_snap_n[0] = s_snap_n[1] = 0;
        memset(s_obj_sub, 0, sizeof s_obj_sub);
    } else {
        int w = 0;
        for (int i = 0; i < s_recs_n; i++) {
            if (++s_recs[i].age > 8) continue;
            s_recs[w++] = s_recs[i];
        }
        s_recs_n = w;
        /* Supersession: an object that captured anything this learn
         * (age==1 after the increment above; captures reset age to 0
         * during the frame) has re-emitted, so its older records --
         * parts the new emission did not include (alternate animation
         * sub-draws, early-exit tails) -- are stale, not cadence gaps.
         * Dropping them stops a previous animation's part painting
         * alongside the new one (measured on a live capture: the player's sub0
         * sword/arm part persisted through animation B, frames
         * 2622-2627, until age-out). Concurrent sub-draws captured
         * in the same frame all carry age 1 and survive together;
         * objects in a cadence gap capture nothing and keep all. */
        {
            uint8_t fresh[32] = { 0 };
            for (int i = 0; i < s_recs_n; i++)
                if (s_recs[i].age == 1 && s_recs[i].key_obj < 32)
                    fresh[s_recs[i].key_obj] = 1;
            w = 0;
            for (int i = 0; i < s_recs_n; i++) {
                if (s_recs[i].age > 1 && s_recs[i].key_obj < 32 &&
                    fresh[s_recs[i].key_obj])
                    continue;
                s_recs[w++] = s_recs[i];
            }
            s_recs_n = w;
        }
        memcpy(s_snap[1], s_snap[0], sizeof s_snap[0]);
        s_snap_n[1] = s_snap_n[0];
        memcpy(s_snap[0], s_recs, sizeof(CrysWsPart) * (size_t)s_recs_n);
        s_snap_n[0] = s_recs_n;
        /* Paint order is depth: top row first (south/front objects paint
         * last), stable for equal rows (emission order breaks ties --
         * the sibling's draw-order rule). Insertion sort on wy. */
        for (int i = 1; i < s_snap_n[0]; i++) {
            CrysWsPart tmp = s_snap[0][i];
            int j = i - 1;
            while (j >= 0 && s_snap[0][j].wy > tmp.wy) {
                s_snap[0][j + 1] = s_snap[0][j];
                j--;
            }
            s_snap[0][j + 1] = tmp;
        }
        memset(s_obj_sub, 0, sizeof s_obj_sub);   /* next frame's sub-draws restart */
    }
    crys_ws_synth_parts();
    if (getenv("CRYS_WS_SPR_TRACE")) {
        int painted = 0;
        for (int i = 0; i < s_snap_n[1]; i++)
            if (s_snap[1][i].loc == s_cache_loc) painted++;
        fprintf(stderr, "SPR loc=%d recs=%d snapn=%d painted=%d firstwx=%d\n",
                loc, s_recs_n, s_snap_n[1], painted,
                s_snap_n[1] > 0 ? s_snap[1][0].wx : -9999);
    }

    uint8_t dims[2] = { pk(0x62FC), pk(0x62FD) };
    int rebuilt = 0;
    if (!s_valid || s_cache_loc != loc || !s_flags_ok ||
        memcmp(flags, s_flags, sizeof flags) != 0)
        rebuilt = crys_ws_build(loc, flags, dims);

    s_bgcap_ok = cyc_render_background(s_bgcap) ? 1 : 0;
    crys_ws_compare_decoded();
    /* Pattern planes are NOT refreshed from the frame capture: at
     * some scroll phases the line-0 capture holds wrong banks (the
     * mid-frame split), and copying it in ate a door tile for ~11
     * frames in a live session (measured: f2617-2627, margin
     * correct west of the seam, tile white east of it). The
     * build-time capture with the location's own banks applied
     * (crys_ws_build) is the pattern source, full stop. */

    /* CRYS_WS_FRAMELOG=<path>: per-frame learn() state, the diagnostic
     * for live-window artifacts (replays do not reproduce live play).
     * CRYS_WS_PROBE_WX/WY additionally logs one world tile's pattern id
     * and both CHR sources' first-row bytes each frame. */
    {
        static FILE *flog;
        static long flog_frame;
        static int probe_wx = -1, probe_wy = -1, probe_init;
        if (!flog) {
            const char *p = getenv("CRYS_WS_FRAMELOG");
            if (p && p[0]) flog = fopen(p, "w");
        }
        if (!probe_init) {
            probe_init = 1;
            const char *pw = getenv("CRYS_WS_PROBE_WX");
            const char *ph = getenv("CRYS_WS_PROBE_WY");
            if (pw && ph) { probe_wx = atoi(pw); probe_wy = atoi(ph); }
        }
        if (flog) {
            int bad = s_match_seen - s_match_score;
            fprintf(flog, "F %ld loc=%d age=%d shown=(%d,%d) rebuilt=%d bad=%d/%d dirtyL=%d dirtyR=%d cacheLoc=%d W=%d H=%d",
                    flog_frame++, loc, s_loc_age, s_shown_x, s_shown_y, rebuilt,
                    bad, s_match_seen, crys_ws_edge_dirty(0), crys_ws_edge_dirty(1),
                    s_cache_loc, s_W, s_H);
            if (probe_wx >= 0 && s_valid && probe_wx < s_W * 32 && probe_wy < s_H * 30) {
                uint8_t pat = s_pat[probe_wy][probe_wx];
                uint16_t ca = (uint16_t)(pat * 16);
                fprintf(flog, " probe(%d,%d) pat=%02X cacheLo=%02X/%02X/%02X/%02X frameLo=%02X/%02X/%02X/%02X mt=%02X",
                        probe_wx, probe_wy, pat,
                        s_chr_cache_ok ? s_chr_cache[ca] : 0,
                        s_chr_cache_ok ? s_chr_cache[ca + 1] : 0,
                        s_chr_cache_ok ? s_chr_cache[ca + 2] : 0,
                        s_chr_cache_ok ? s_chr_cache[ca + 3] : 0,
                        cyc_render_frame_chr(ca), cyc_render_frame_chr((uint16_t)(ca + 1)),
                        cyc_render_frame_chr((uint16_t)(ca + 2)), cyc_render_frame_chr((uint16_t)(ca + 3)),
                        s_mt[probe_wy >> 1][probe_wx >> 1]);
                /* Door-row dump: decode pat + attr across the probe rows. */
                for (int yy = probe_wy - 1; yy <= probe_wy + 2; yy++) {
                    fprintf(flog, " prow%d:", yy);
                    if (yy >= 0 && yy < s_H * 30)
                        for (int i = 18; i < 27; i++)
                            fprintf(flog, " %d:%02X/%d", i, s_pat[yy][i],
                                    s_mattr[yy >> 1][i >> 1]);
                }
            }
            fprintf(flog, "\n");
        }
    }
}

/* How much of the map the game could ever show: the location rectangle. */
int crys_ws_world_fill(int *left, int *right, int *total)
{
    int wpx = s_valid ? s_W * 256 : 0;
    int l = s_shown_x < 0 ? 0 : (s_shown_x > wpx ? wpx : s_shown_x);
    int r = wpx - (s_shown_x + 256);
    if (r < 0) r = 0;
    if (left) *left = l;
    if (right) *right = r;
    if (total) *total = wpx;
    return wpx;
}

/* ------------------------------------------------------------------ *
 * The seam gate
 * ------------------------------------------------------------------ */

int crys_ws_gate_ok;

/* Redraw-edges option: paint the entering-edge art columns from the
 * decode, but ONLY on frames where the streamer is actually late there
 * (per-edge flags from the gate comparison, below). Default on (the
 * manifest default). */
static int s_redraw_edges = 1;
void crys_ws_set_redraw_edges(int on) { s_redraw_edges = on != 0; }
int crys_ws_edge_dirty(int side) { return s_redraw_edges && s_edge_dirty[side & 1]; }

/* Per-tile-column streamer-late flag (relative column 0..31 of the shown
 * window) from the last gate comparison. The lag runs several columns
 * deep on diagonal movement (row+column queue at 1 entry/NMI), so the
 * repaint region is per-column, not a fixed band. */
int crys_ws_col_dirty(int rel) { return s_redraw_edges && rel >= 0 && rel < 32 && s_col_dirty[rel]; }

/* Top entering tile row (the vertical analogue of the side bands):
 * canvas rows whose world tile row is the gate window's first row.
 * Repainted from the decode like the bands when redraw-edges is on;
 * the bank exemption is bypassed there (see crys_ws_bank_ui). */
int crys_ws_decode_row(int y)
{
    return s_redraw_edges && y >= 0 && y < 240 &&
           ((s_shown_y + y) >> 3) == (s_shown_y >> 3);
}

/* Did this composite write a sprite pixel at native (off, y)? The
 * host's native copy preserves those pixels (ownership). */
int crys_ws_spr_painted(int off, int y)
{
    return off >= 0 && off < 256 && y >= 0 && y < 240 &&
           s_spr_painted[y * 256 + off];
}

/* How many playfield cells of the decoded location disagree with the
 * machine's own tiles/attributes, and how many were compared. */
int crys_ws_gate_diff(int *seen)
{
    if (seen) *seen = s_match_seen;
    return s_match_seen - s_match_score;
}

/* The camera's displayed position, for diagnostics. */
void crys_ws_position(long *x, long *y)
{
    if (x) *x = s_shown_x;
    if (y) *y = s_shown_y;
}

/* The seam gate. A correct decode disagrees only where the machine's
 * streamer has not rewritten a cell yet (measured <= ~10% on the worst
 * settled frame, typically <1%); a wrong location/tileset disagrees by
 * a fifth or more. 15% sits between (see below), with declined
 * locations refused outright. */
int crys_ws_gate(void)
{
    int bad = s_match_seen - s_match_score;
    /* Young locations paint regardless of mismatch: during the entry
     * redraw the NT is mid-sweep (mismatch up to 100% on the newest
     * location's first frames), but the DECODE is already the correct
     * final art, rendered through the frame's captured palette so it
     * fades in with the centre. Declining those frames flickered the
     * margins off at every location change (measured on a windowed
     * capture, section 23.8). The mismatch gate reasserts itself from
     * age 40 on, which bounds any hypothetical wrong-decode exposure to
     * the entry window. Frames with no comparable cells (fade apex)
     * still decline. */
    /* Threshold 15%, measured: streamer-lag transients reach 10.03% on
     * the worst settled frame of the town walk (a diagonal-move frame);
     * a wrong tileset mismatches ~19% even at its BEST alignment and far
     * more at the formula alignment, a wrong location ~90%. 15% keeps
     * single-frame transient spikes from flickering the margin off. */
    /* Settled gate on UI-classified cells only: streamer-late cells
     * (stale tile or attr-only lag) are expected during pans and
     * spike past 15% on diagonal movement (measured on a live capture:
     * 118/768 = 15.4% for two frames, margins flashing off) --
     * they are already classified and excluded here. A wrong
     * decode mismatches as UI everywhere (its tiles match the
     * decode nowhere, stale positions included), so the 32-cell
     * UI bound still refuses it outright. */
    crys_ws_gate_ok = s_valid && !(s_ext & 0x80) &&
                      (s_loc_age < 40 ||
                       (s_match_seen > 0 && s_ui_cells <= 32));
    if (getenv("CRYS_WS_GATE_TRACE"))
        fprintf(stderr, "GATE bad=%d of %d ok=%d loc=%d age=%d ui=%d\n",
                bad, s_match_seen, crys_ws_gate_ok, s_loc, s_loc_age, s_ui_cells);
    return bad;
}

/* ------------------------------------------------------------------ *
 * The compositor
 * ------------------------------------------------------------------ */

/* One decoded background pixel at world pixel (wx, wy), inside the
 * location rectangle: pattern planes from the CHR cache captured at
 * build time with the location's own banks applied (see
 * crys_ws_build); palette from the frame's capture, so margins fade
 * with the centre. Defined above (crys_ws_pixel_v, before
 * crys_ws_compare_decoded). */

/* ------------------------------------------------------------------ *
 * Margin sprites
 * ------------------------------------------------------------------ */

/* Read-only capture at DrawMetasprite's per-part loop tops ($8331 normal,
 * $8380 mirrored; bank $0E at $8000), BEFORE the game's per-part cull
 * (the ROR/EOR range test at $8337): the part quad is (dx, dy, attr,
 * pattern) at ($15),Y; $11/$12 is the object's 16-bit screen X, $13 its
 * screen Y low byte, $1A the pattern-bank adjustment, $19 the priority
 * addend. The world anchor is frozen at capture (screen pos + the
 * working scroll then), because the machine's own copy is frozen at
 * the emission that produced it -- reading the anchor live tears
 * straddling characters at the seam when the camera steps (the sibling
 * project's measured failure, research section 23.8's sibling notes).
 *
 * Parts are painted from the PREVIOUS frame's captures plus any part
 * first captured this frame: emission during frame F builds the OAM
 * the PPU draws in F+1 (DMA in the NMI), so an existing part's margin
 * copy must be on the same time base as the machine's copy in the same
 * picture -- but a part with no previous record (a spawning object)
 * would only gain a frame of latency from that rule, and shows at
 * once. Inside the native block, pixels paint only where the
 * machine painted no sprite (ownership mask), so no margin copy
 * ever lands on a machine sprite pixel at any aspect. */
/* (CrysWsPart and the capture buffers are declared near the top of the
 * file, before crys_ws_learn's snapshot rotation.) */

static int crys_ws_sprite_hook(uint16_t addr)
{
    if (!s_sprites_on) return 0;
    CycModRegs regs;
    cyc_mod_regs(&regs);
    if (addr == 0x8268) {
        /* DrawMetasprite entry: X = object index. Pin it (and the
         * sub-draw counter -- the $580 second-metasprite path re-enters
         * here with the same X) for the loop-top captures that follow.
         * Out-of-range indices go to the discard bin (64), never guessed. */
        s_cur_obj = regs.x < 32 ? regs.x : 64;
        s_cur_sub = s_cur_obj < 64 ? s_obj_sub[s_cur_obj]++ : 0;
        return 0;
    }
    uint16_t ptr = (uint16_t)(pk(0x15) | (pk(0x16) << 8));
    uint16_t base = (uint16_t)(ptr + regs.y);
    uint8_t dx = pk(base);
    if (dx == 0x80) return 0;              /* end-of-metasprite sentinel */
    uint8_t dy = pk((uint16_t)(base + 1));
    uint8_t attr0 = pk((uint16_t)(base + 2));
    uint8_t pat0 = pk((uint16_t)(base + 3));
    /* $12 is the object's SCREEN X low byte (the caller pre-culls whole
     * objects off-screen; per-part cull at $8337 is the ROR/EOR trick on
     * $12 + dx). There is no high byte to read. Measured against live
     * OAM over 5,126 matched parts: the NORMAL branch is exact with
     * screenX16 = $12 + dx, the MIRRORED branch is exact with
     * $12 - 1 - dx - 8 (its -$08 path rounds the other way). A single
     * shared bias makes one branch exactly wrong by 1px. */
    int objx16 = pk(0x12) - (addr == 0x8380 ? 1 : 0);
    int sx16;
    uint8_t attr;
    if (addr == 0x8380) {
        /* Mirrored: screen dx' = -dx - 8, h-flip bit forced. */
        sx16 = objx16 - (int8_t)dx - 8;
        attr = (uint8_t)((attr0 | pk(0x19)) ^ 0x40);
    } else {
        sx16 = objx16 + (int8_t)dx;
        attr = (uint8_t)(attr0 | pk(0x19));
    }
    int sy16 = pk(0x13) + (int8_t)dy;
    if (getenv("CRYS_WS_SPR_DUMP"))
        fprintf(stderr, "RECY obj=%d recx=%d recy=%d z13=%d showy=%d scr5c0=%d scr5e0=%d\n",
                s_cur_obj,
                pk((uint16_t)(0x70 + s_cur_obj)) | (pk((uint16_t)(0x90 + s_cur_obj)) << 8),
                pk((uint16_t)(0xB0 + s_cur_obj)) | (pk((uint16_t)(0xD0 + s_cur_obj)) << 8),
                pk(0x13), (int8_t)pk(0x05) * 240 + pk(0x04),
                pk((uint16_t)(0x5C0 + s_cur_obj)), pk((uint16_t)(0x5E0 + s_cur_obj)));
    if (getenv("CRYS_WS_SPR_DUMP"))
        fprintf(stderr, "DUMP stamp=%d addr=%04X obj=%d sub=%d y=%02X "
                "z12=%02X z13=%02X w02=%d latch=%d cam=%d d3a=%d "
                "dx=%02X dy=%02X at=%02X pat=%02X tile=%02X attr=%02X sx16=%d sy16=%d\n",
                s_spr_stamp, addr, s_cur_obj, s_cur_sub, regs.y,
                pk(0x12), pk(0x13), pk_s16(0x02), pk_s16(0x07D8),
                pk_s16(0x3C), (int8_t)pk(0x3A),
                dx, dy, attr0, pat0,
                (uint8_t)(pat0 + pk(0x1A)), attr, sx16, sy16);
    int shownx = pk_s16(0x02);
    int showny = (int8_t)pk(0x05) * 240 + pk(0x04);
    if (s_cur_obj >= 64) return 0;   /* discard bin: no valid entry seen */
    int slot = -1;
    for (int i = 0; i < s_recs_n; i++)
        if (s_recs[i].key_obj == s_cur_obj && s_recs[i].key_sub == s_cur_sub &&
            s_recs[i].key_y == regs.y) { slot = i; break; }
    if (slot < 0 && s_recs_n < CRYS_WS_MAXPARTS) slot = s_recs_n++;
    if (slot >= 0) {
        s_recs[slot].wx = (int16_t)(sx16 + shownx);
        s_recs[slot].wy = (int16_t)(sy16 + showny);
        s_recs[slot].tile = (uint8_t)(pat0 + pk(0x1A));
        s_recs[slot].attr = attr;
        s_recs[slot].loc = (uint8_t)s_loc;
        s_recs[slot].synth = 0;
        s_recs[slot].key_obj = s_cur_obj;
        s_recs[slot].key_sub = s_cur_sub;
        s_recs[slot].key_y = (uint8_t)regs.y;
        s_recs[slot].age = 0;
        s_recs[slot].stamp = s_spr_stamp;
    }
    return 0;   /* observe only: the game runs every instruction */
}

void crys_ws_register_sprite_hooks(void)
{
    nes_mod_register_function_entry_plugin(
        "crystalis.widescreen.sprites-normal", 0x8331, crys_ws_sprite_hook);
    nes_mod_register_function_entry_plugin(
        "crystalis.widescreen.sprites-mirrored", 0x8380, crys_ws_sprite_hook);
    nes_mod_register_function_entry_plugin(
        "crystalis.widescreen.sprites-entry", 0x8268, crys_ws_sprite_hook);
}

void crys_ws_sprites_set_enabled(int on)
{
    s_sprites_on = on != 0;
    nes_mod_set_function_hook_enabled("crystalis.widescreen.sprites-normal", on);
    nes_mod_set_function_hook_enabled("crystalis.widescreen.sprites-mirrored", on);
    nes_mod_set_function_hook_enabled("crystalis.widescreen.sprites-entry", on);
    if (!on) { s_recs_n = 0; s_snap_n[0] = s_snap_n[1] = 0; }
}

/* Background pattern value at a world pixel (0 = transparent), for the
 * behind-background clip when painting margin sprites. */
static int crys_ws_bg_v(int wx, int wy)
{
    uint8_t pat = s_pat[wy >> 3][wx >> 3];
    uint16_t chr = (uint16_t)(pat * 16 + (wy & 7));
    uint8_t lo = s_chr_cache_ok ? s_chr_cache[chr] : cyc_render_frame_chr(chr);
    uint8_t hi = s_chr_cache_ok ? s_chr_cache[chr + 8]
                                : cyc_render_frame_chr((uint16_t)(chr + 8));
    int bit = 7 - (wx & 7);
    return ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
}

/* Paint the world over the canvas.
 *
 * The native columns are the machine's own picture, copied over the canvas
 * by the caller, so they are not drawn here. The margins are the decoded
 * location at the displayed scroll: worldX = shown + canvas offset,
 * worldY the
 * picture row's world row inside its screen. Outside the location
 * rectangle: solid black. */
/* Sprite coverage mask over the native picture, from the frame's own
 * OAM and pattern capture. Decode repaint must never paint over a
 * sprite pixel: the repainted bands are background only, and in steady
 * state an unconditional band repaint erased sprites crossing cols
 * 8..23 / 240..255 every frame (measured: ~200 px/frame at a stationary
 * camera). A pixel an opaque sprite touches keeps the machine's own
 * composited pixel. */
static uint8_t s_spr_mask[256 * 240];
static void crys_ws_build_sprite_mask(void)
{
    memset(s_spr_mask, 0, sizeof s_spr_mask);
    const uint8_t *oam = cyc_render_oam();
    if (!oam) return;
    for (int i = 0; i < 64; i++) {
        const uint8_t *s = oam + i * 4;
        int top = s[0] + 1;              /* OAM Y is the row above the sprite */
        int tile = s[1];
        int attr = s[2];
        int sx = s[3];
        if (s[0] >= 239) continue;       /* hidden */
        int h16 = cyc_render_line_sprite16(top < 240 ? top : 239) ? 1 : 0;
        int h = h16 ? 16 : 8;
        uint16_t table = cyc_render_line_sprite_table(top < 240 ? top : 239);
        for (int ry = 0; ry < h; ry++) {
            int y = top + ry;
            if (y < 0 || y >= 240) continue;
            int trow = (attr & 0x80) ? (h - 1 - ry) : ry;      /* v-flip */
            int t = tile;
            uint16_t base;
            if (h16) {
                base = (uint16_t)(((tile & 1) << 12) | ((tile & 0xFE) << 4));
                if (trow >= 8) { base = (uint16_t)(base + 16); trow -= 8; }
            } else {
                base = (uint16_t)(table | (tile << 4));
            }
            (void)t;
            uint8_t lo = cyc_render_frame_chr((uint16_t)(base + trow));
            uint8_t hi = cyc_render_frame_chr((uint16_t)(base + trow + 8));
            for (int rx = 0; rx < 8; rx++) {
                int x = sx + rx;
                if (x < 0 || x >= 256) continue;
                int fx = (attr & 0x40) ? rx : 7 - rx;          /* h-flip */
                int v = ((lo >> fx) & 1) | (((hi >> fx) & 1) << 1);
                if (v) s_spr_mask[y * 256 + x] = 1;
            }
        }
    }
}

int crys_ws_keep_native(int off, int y)
{
    if (off < 8 || off >= 256 || y < 0 || y >= 240) return 0;
    if (s_spr_mask[y * 256 + off]) return 1;
    long wx = (long)s_shown_x + off;
    long wy = (long)s_shown_y + y;
    if (wx < 0 || wx >= (long)s_W * 256 || wy < 0 || wy >= (long)s_H * 240)
        return 1;
    if (s_ui_world[s_ui_cur][wy >> 3][wx >> 3]) return 1;
    {
        int vdec = 0;
        uint32_t c = crys_ws_pixel_v((int)wx, (int)wy, &vdec);
        if (crys_ws_bank_ui(wx, wy, off, y, c, vdec)) return 1;
    }
    return 0;
}

int crys_ws_compositor(uint32_t *out, int width, int height, int native_x0,
                       int include_native)
{
    (void)include_native;
    memset(s_spr_painted, 0, sizeof s_spr_painted);
    if (!s_valid) return 0;
    s_bgcap_ok = cyc_render_background(s_bgcap) ? 1 : 0;
    crys_ws_build_sprite_mask();
    /* Native columns the caller copies back over (skip = machine's own):
     * normally cols 8..255 (cols 0..7 are decode-painted, see below).
     * With redraw-edges on, the entering-edge TWO art columns
     * (8..23 left / 240..255 right -- a full attribute-byte width, so no
     * seam can form inside a palette quadrant) are ALWAYS
     * decode-painted, and any further tile column the gate found
     * streamer-late this frame (the lag runs several columns deep on
     * diagonal movement -- measured: a whole house missing for ~4
     * frames while its columns were still queued) is decode-painted
     * too. Per-column, from s_col_dirty. In steady state the decode is
     * pixel-identical to the native (measured), so painting it changes
     * only transient pixels. */
    int wpx = s_W * 256, hpx = s_H * 240;
    for (int y = 0; y < height && y < 240; y++) {
        /* Plain addition, NOT modulo-240 within the screen: when the
         * picture's rows cross a screen boundary the world continues into
         * the NEXT screen (the NT is cyclic and the streamer writes the
         * entering row into NT row 0). Wrapping within the screen repeats
         * the screen's top rows at the picture's top — measured on a
         * windowed capture (research section 23.8): margins reverted to
         * bottom-of-town art on every vertical move past lo+y >= 240.
         * The same plain addition carries the world beside the status
         * bar (rows >= crys_ws_map_rows): wy continues into the screen
         * below the playfield, clipped to the rectangle. */
        int wy = s_shown_y + y;
        uint32_t *rowout = out + (size_t)y * width;
        int anchor_row = (y == 224 || y == 225);
        for (int x = 0; x < width; x++) {
            int off = x - native_x0;
            int rel = off >> 3;
            int native_col = (off >= 8 && off < 256);
            /* The last map row is never repainted: the machine's
             * scanline IRQ switches CHR banks a line early, so stock
             * renders that row from status-band banks and the
             * location-bank decode would paint wrong pixels there
             * every frame (measured: tile $37 row 7, green in stock,
             * orange from the cache). Native copy only (the caller
             * copies it, via the y >= map_rows-1 branch). */
            /* Decode-painted this row:
             * - margins (off<0, off>=256) and the fill stripe (cols
             *   0..7): ALWAYS, map rows and status rows alike. They are
             *   decode-only territory (tying them to redraw_edges left
             *   black margins with the option off, measured), and cols
             *   0..7 are the PPU's left-fill fetch: during horizontal
             *   scrolls they flicker (up to 85% disagreeing with the
             *   decode on pan frames — visible in stock too). Painting
             *   the world there makes the canvas one continuous map:
             *   west margin ends at shownX-1, stripe carries
             *   shownX..shownX+7, native art resumes at shownX+8.
             * - native art cols: only on map rows before the last,
             *   when gate-flagged or in the redraw-edges bands. The
             *   caller copies native over the rest afterwards.
             * Status-band native cols are never decode-painted: the
             * status art (box, text) is the machine's own there. */
            int decode_col = (off < 0) || (off >= 256) ||
                             (off >= 0 && off < 8);
            /* The top gate tile row is the vertical entering edge
             * (the analogue of the side bands): while scrolling up
             * the streamer writes it late, and at a 240px screen
             * crossing the machine renders it from status banks for
             * a few frames (measured on a live capture). Repaint it like the
             * bands; steady state decode==native there. */
            if (!decode_col && y < crys_ws_map_rows - 1 &&
                (crys_ws_col_dirty(rel) ||
                 (s_redraw_edges && (rel <= 2 || rel >= 30)) ||
                 (s_redraw_edges && ((wy >> 3) == (s_shown_y >> 3)))))
                decode_col = 1;
            if (y >= crys_ws_map_rows && native_col) continue;
            if (!decode_col) continue;   /* machine's own pixels */
            if (anchor_row && (off < 8 || off >= 256)) {
                rowout[x] = 0xFF000000u;   /* solid black, like every
                                              * other outside-rect area */
                continue;
            }
            /* A sprite pixel is the machine's own too: repainting
             * background decode over it would erase the sprite. */
            if (off >= 0 && off < 256 && y >= 0 && y < 240 &&
                s_spr_mask[y * 256 + off])
                continue;
            long wx = (long)s_shown_x + off;
            if (wx < 0 || wx >= wpx || wy < 0 || wy >= hpx) {
                /* Outside the location rectangle. In the margins and
                 * the fill stripe that is solid black (there is no machine
                 * pixel to keep). Over native cols 8..255 it is the
                 * machine's own cyclic-nametable art -- stock shows it,
                 * so keep it: painting backdrop there replaced the
                 * last native column(s) at the location's edge every
                 * frame (measured: col 255, 187 rows, steady state). */
                if (native_col) continue;
                rowout[x] = 0xFF000000u;   /* solid black, not the
                                              * backdrop colour */
                continue;
            }
            /* UI world tile (dialog/menu): never decode-paint over
             * it in native cols >= 8 (keep_native shows the game's
             * pixels there). Margin/stripe (off < 8) always paint:
             * dialog never extends there (stock clips it), and a
             * stale UI mark on an exiting tile would black-bar the
             * margin (measured on a live capture: tile16 black bar). */
            if (off >= 8 && s_ui_world[s_ui_cur][wy >> 3][wx >> 3]) {
                if (getenv("CRYS_WS_SYN_TRACE") && off < 0 && y == 100)
                    fprintf(stderr, "UISKIP y=%d off=%d wx=%ld wy=%d tile=(%d,%d)\n",
                            y, off, wx, wy, (int)(wy >> 3), (int)(wx >> 3));
                continue;
            }
            {
                int vdec = 0;
                uint32_t c = crys_ws_pixel_v((int)wx, wy, &vdec);
                if (crys_ws_bank_ui(wx, wy, off, y, c, vdec)) continue;
                rowout[x] = c;
            }
        }
    }

    /* Margin sprites from the previous frame's captures. The caller
     * copies the native picture over the centre afterwards, so parts
     * the machine painted are overwritten there and only margin
     * pixels survive. Behind-background parts clip against the decoded
     * background's opaque pixels (and vanish over solid black). */
    if (s_sprites_on && !getenv("CRYS_WS_NO_SPRITES")) {
        /* Paint list: the previous learn's snapshot (the emission the
         * machine's own copy in this picture came from — same time base,
         * so a straddling character's two halves share a pose), PLUS any
         * part captured this frame that has no (object, part-offset)
         * record in that snapshot. A newly spawning/emitting object
         * (measured on a live capture: the girl at F401, first captured that frame,
         * absent from the F401 picture and popping in at F402 under a
         * previous-only paint) must show the frame it is emitted: for a
         * part the machine never drew there is no pose to stay
         * consistent with, only latency. Existing parts keep their
         * previous values; only genuinely new (object, offset) keys
         * paint immediately. Merged list is re-sorted by wy (depth). */
        static CrysWsPart s_paint[CRYS_WS_MAXPARTS];
        int n = s_snap_n[1];
        memcpy(s_paint, s_snap[1], sizeof(CrysWsPart) * (size_t)n);
        for (int i = 0; i < s_snap_n[0] && n < CRYS_WS_MAXPARTS; i++) {
            const CrysWsPart *q = &s_snap[0][i];
            /* Spawn latency is per OBJECT, not per part: a part whose
             * key is new because the animation version changed (part
             * offsets/keys shift between walking frames) belongs to
             * the NEXT picture's emission -- painting it now puts it
             * one player-delta ahead of the machine's copy (measured
             * live capture: hair part ghost (+2,-3) for exactly the switch
             * frame). Only an object with no previous-snapshot parts
             * at all is genuinely newly appearing (live capture girl). */
            int exists = 0;
            for (int k = 0; k < s_snap_n[1]; k++)
                if (s_snap[1][k].key_obj == q->key_obj) { exists = 1; break; }
            if (!exists) s_paint[n++] = *q;
        }
        /* Synthesised parts for objects with no captured record in
         * the paint list (never emitted this location): captured
         * parts win per object. */
        {
            int n_captured = n;
            for (int i = 0; i < s_synth_n && n < CRYS_WS_MAXPARTS; i++) {
                const CrysWsPart *q = &s_synth[i];
                int has = 0;
                for (int k = 0; k < n_captured; k++)
                    if (s_paint[k].key_obj == q->key_obj) { has = 1; break; }
                if (!has) s_paint[n++] = *q;
            }
        }
        for (int i = 1; i < n; i++) {
            CrysWsPart tmp = s_paint[i];
            int j = i - 1;
            while (j >= 0 && s_paint[j].wy > tmp.wy) {
                s_paint[j + 1] = s_paint[j];
                j--;
            }
            s_paint[j + 1] = tmp;
        }
        const CrysWsPart *parts = s_paint;
        if (getenv("CRYS_WS_SYN_TRACE")) {
            int n16 = 0, mx0 = -1, mx1 = -1;
            for (int i = 0; i < n; i++) if (parts[i].key_obj == 16) n16++;
            for (int i = 0; i < s_snap_n[0]; i++)
                if (s_snap[0][i].stamp > mx0) mx0 = s_snap[0][i].stamp;
            for (int i = 0; i < s_snap_n[1]; i++)
                if (s_snap[1][i].stamp > mx1) mx1 = s_snap[1][i].stamp;
            fprintf(stderr, "PAINTLIST n=%d obj16=%d synthn=%d snap0=%d snap1=%d mx0=%d mx1=%d stamp=%d shown=(%d,%d)\n",
                    n, n16, s_synth_n, s_snap_n[0], s_snap_n[1], mx0, mx1,
                    s_spr_stamp, s_shown_x, s_shown_y);
        }
        for (int i = 0; i < n; i++) {
            const CrysWsPart *p = &parts[i];
            if (p->loc != s_cache_loc) continue;
            /* Dedupe by part identity INCLUDING sub-draw: the second
             * metasprite ($580) reuses the same part offsets at a
             * different anchor -- deduping across subs drops the
             * first metasprite's parts (measured on a live capture: slime's
             * right part eaten frame by frame as sub1 captures
             * landed). Same-sub records for one part across frames
             * are overwritten in place at capture, so same-sub
             * duplicates cannot accumulate. */
            int newer = 0;
            for (int k = 0; k < n; k++) {
                if (k == i) continue;
                const CrysWsPart *q = &parts[k];
                if (q->key_obj == p->key_obj && q->key_sub == p->key_sub &&
                    q->key_y == p->key_y &&
                    q->stamp > p->stamp) { newer = 1; break; }
            }
            if (newer) {
                if (getenv("CRYS_WS_SYN_TRACE") && p->key_obj == 16)
                    fprintf(stderr, "PAINTSKIP obj16 y=%02X stamp=%d newer\n", p->key_y, p->stamp);
                continue;
            }
            int cx = native_x0 + (p->wx - s_shown_x);
            /* Anchors are OAM coordinates: the caller stores sy16 =
             * desired_screen_y - 1 (PPU draws a sprite at OAM_Y + 1),
             * and both capture and synth anchors inherit that -1.
             * Painting at the anchor therefore sits 1px above the
             * machine's copy -- invisible while mask-covered in
             * native cols, but a 1px step at the seam when a synth/
             * captured margin copy hands off to the machine copy
             * (measured live-capture replay: girl skin ytop 86 in margin,
             * 87 in native, stepping exactly at off8). +1 aligns. */
            int cy = p->wy - s_shown_y + 1;
            int line = cy < 0 ? 0 : (cy > 239 ? 239 : cy);
            int h16 = cyc_render_line_sprite16(line) ? 1 : 0;
            if (getenv("CRYS_WS_SYN_TRACE") && p->key_obj == 16)
                fprintf(stderr, "PAINT obj16 tile=%02X wx=%d wy=%d cy=%d line=%d h16=%d table=%04X cx=%d\n",
                        p->tile, p->wx, p->wy, cy, line, h16,
                        cyc_render_line_sprite_table(line), cx);
            if (getenv("CRYS_WS_SYN_TRACE") && p->key_obj == 1)
                fprintf(stderr, "PAINT obj1 sub=%d y=%02X tile=%02X stamp=%d wx=%d wy=%d cx=%d cy=%d synth=%d\n",
                        p->key_sub, p->key_y, p->tile, p->stamp, p->wx, p->wy, cx, cy, p->synth);
            int rows = h16 ? 16 : 8;
            uint16_t table = cyc_render_line_sprite_table(line);
            for (int r = 0; r < rows; r++) {
                int py = cy + r;
                if (py < 0 || py >= 240) continue;
                int trow = (p->attr & 0x80) ? (rows - 1 - r) : r;
                uint16_t base;
                if (h16) {
                    base = (uint16_t)(((p->tile & 1) << 12) |
                                      ((p->tile & 0xFE) << 4));
                    if (trow >= 8) { base = (uint16_t)(base + 16); trow -= 8; }
                } else {
                    base = (uint16_t)(table | (p->tile << 4));
                }
                /* Pattern planes from the build-time CHR cache (the
                 * location's own banks, as the background decode):
                 * the frame capture's line-0 window holds wrong banks
                 * at some scroll phases and would resolve sprite
                 * tiles from them (measured on a live capture F3: only the top
                 * rows of a synthesised sprite landed). */
                uint8_t lo = s_chr_cache_ok ? s_chr_cache[base + trow]
                                            : cyc_render_frame_chr((uint16_t)(base + trow));
                uint8_t hi = s_chr_cache_ok ? s_chr_cache[base + trow + 8]
                                            : cyc_render_frame_chr((uint16_t)(base + trow + 8));
                for (int c = 0; c < 8; c++) {
                    int px = cx + c;
                    if (px < 0 || px >= width) continue;
                    int off = px - native_x0;
                    /* Ownership, not geometry (the sibling model's
                     * rule): inside the native block, paint only where
                     * the machine painted no sprite pixel (the frame
                     * OAM mask); in the margins and the revealed
                     * stripe (cols 0..7, PPUMASK-clipped in stock)
                     * always paint. A blanket cols-8..255 clip leaves
                     * dead zones where the game culls a part the
                     * machine cannot draw (measured on a live capture: a girl
                     * eaten at the east seam for 9 frames crossing
                     * sx16 256..259, where the game hides the part
                     * and the clip skipped it). Where the machine DID
                     * paint (mask set) we never draw over it. */
                    if (off >= 8 && off < 256 && s_spr_mask[py * 256 + off])
                        continue;
                    /* Defensive fringe suppression (native cols): a
                     * painted copy offset by <=2px from the machine's
                     * (stale-anchor paints measured on a live capture/35/36/37:
                     * hair-part fringe for one frame, latch and paint
                     * list both exonerated by trace) shows only where
                     * it extends past the machine sprite. Suppress
                     * painted pixels within 2px of any machine sprite
                     * pixel in native cols; margin/stripe unaffected
                     * (no machine sprite there to fringe against, and
                     * culled edge parts live at off>=256). */
                    if (off >= 8 && off < 256) {
                        int near = 0;
                        for (int dy2 = -2; dy2 <= 2 && !near; dy2++) {
                            int yy = py + dy2;
                            if (yy < 0 || yy >= 240) continue;
                            for (int dx2 = -2; dx2 <= 2; dx2++) {
                                int xx = off + dx2;
                                if (xx < 0 || xx >= 256) continue;
                                if (s_spr_mask[yy * 256 + xx]) { near = 1; break; }
                            }
                        }
                        if (near) continue;
                    }
                    /* Synthesised parts paint everywhere ownership
                     * allows (the candidacy gate in crys_ws_synth_parts
                     * already excludes inactive slots): restricting
                     * synthesis to the margins instead cut a legit
                     * synth object in half at off256 as it crossed
                     * into the native picture (measured on a live capture: the
                     * girl entering from the east margin, occluded
                     * from the waist westward at the boundary). */
                    if ((py == 224 || py == 225) && (off < 8 || off >= 256))
                        continue;   /* tooling anchor rows stay black */
                    int fx = (p->attr & 0x40) ? c : 7 - c;
                    int v = ((lo >> fx) & 1) | (((hi >> fx) & 1) << 1);
                    if (!v) continue;
                    if (p->attr & 0x20) {
                        int bgx = s_shown_x + off;
                        int bgy = s_shown_y + py;
                        if (bgx < 0 || bgx >= wpx || bgy < 0 || bgy >= hpx)
                            continue;
                        if (crys_ws_bg_v(bgx, bgy)) continue;
                    }
                    if (off >= 0 && off < 256)
                        s_spr_painted[py * 256 + off] = 1;
                    out[(size_t)py * width + px] =
                        cyc_render_frame_color(16 + (p->attr & 3) * 4 + v);
                }
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ *
 * The camera
 * ------------------------------------------------------------------ */

/* IS THIS SCREEN PANNABLE? (Unchanged from the strip design: a drift of
 * the scroll within +-16 px/frame marks a panning map screen.) */
static int s_cam_last;
static int s_cam_init;
static int s_pannable;

int crys_ws_track_camera(int sx)
{
    if (!s_cam_init) { s_cam_last = sx; s_cam_init = 1; return 0; }
    int d = sx - s_cam_last;
    if (d > 256) d -= 512;
    else if (d < -256) d += 512;
    if (d != 0 && d >= -16 && d <= 16) {
        s_pannable = 1;               /* the camera is following the player */
    }
    if (getenv("CRYS_WS_CAM_TRACE"))
        fprintf(stderr, "CAM d=%d pannable=%d\n", d, s_pannable);
    s_cam_last = sx;
    return s_pannable;
}

int crys_ws_pannable(void) { return s_pannable; }
