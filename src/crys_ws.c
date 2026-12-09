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
/* The location's CHR window, captured at build time with its own banks
 * applied (see crys_ws_build). */
static uint8_t s_chr_cache[0x2000];
static int s_chr_cache_ok;
/* Per-edge streamer-late flags from the last gate comparison. */
static int s_edge_dirty[2];   /* [0]=left art column, [1]=right art column */
/* Per-TILE-COLUMN streamer-late flags (relative columns 0..31 of the
 * shown window): the lag can run several columns deep on diagonal
 * movement (row+column queue), so repainting is per-column, not a fixed
 * band width. */
static int s_col_dirty[32];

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
    if (!s_valid) { s_match_score = 0; s_match_seen = 0; return; }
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
            }
        }
    }
    s_match_seen = n;
    s_match_score = score;
    crys_ws_conflicts += (n - score);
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
     * live7 vector, headless) is latch(F) == working(F-1): the NMI
     * latches $02-$05 into $07D8-$07DB for the frame being drawn. In a
     * live windowed session the frame-end snapshot occasionally runs
     * AFTER the next frame's NMI has already rewritten the latch (or
     * mid-rewrite, torn), so shown_x is off by the camera's per-frame
     * delta for one frame -- every decode-painted column then shears
     * 1-2px against the native copy at repaint boundaries (measured:
     * live7 f2590, one door line distorted for exactly one frame).
     * When the latch disagrees with last frame's working copy, the
     * working copy is the scroll this picture used; take it. Identity
     * whenever the invariant holds, so headless output is unchanged. */
    {
        static int have_prev, prev_wx, prev_wylo, prev_wyhi;
        int wx = pk_s16(0x02);
        int wylo = pk(0x04), wyhi = pk(0x05);
        if (have_prev) {
            if (shown_x != prev_wx) shown_x = prev_wx;
            if (shown_ylo != prev_wylo || shown_yhi != prev_wyhi) {
                shown_ylo = prev_wylo;
                shown_yhi = prev_wyhi;
            }
        }
        prev_wx = wx; prev_wylo = wylo; prev_wyhi = wyhi;
        have_prev = 1;
    }
    if (shown_ylo >= 240) {        /* defensive: the adders keep it < 240 */
        shown_yhi += shown_ylo / 240;
        shown_ylo %= 240;
    }
    uint8_t flags[12];
    for (int i = 0; i < 12; i++) flags[i] = pk((uint16_t)(0x62F0 + i));

    if (loc != s_loc) {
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

    uint8_t dims[2] = { pk(0x62FC), pk(0x62FD) };
    int rebuilt = 0;
    if (!s_valid || s_cache_loc != loc || !s_flags_ok ||
        memcmp(flags, s_flags, sizeof flags) != 0)
        rebuilt = crys_ws_build(loc, flags, dims);

    crys_ws_compare_decoded();
    /* Pattern planes are NOT refreshed from the frame capture: at
     * some scroll phases the line-0 capture holds wrong banks (the
     * mid-frame split), and copying it in ate a door tile for ~11
     * frames in a live session (measured: live5 f2617-2627, margin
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
 * streamer has not rewritten a cell yet (measured <= ~6% on the worst
 * sampled frame, typically <0.1%); a wrong location/tileset disagrees by
 * a fifth or more. 10% sits between, with the entry-redraw window and
 * declined locations refused outright. */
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
    crys_ws_gate_ok = s_valid && !(s_ext & 0x80) &&
                      (s_loc_age < 40 ||
                       (s_match_seen > 0 && bad * 20 <= s_match_seen * 3));
    if (getenv("CRYS_WS_GATE_TRACE"))
        fprintf(stderr, "GATE bad=%d of %d ok=%d loc=%d age=%d\n",
                bad, s_match_seen, crys_ws_gate_ok, s_loc, s_loc_age);
    return bad;
}

/* ------------------------------------------------------------------ *
 * The compositor
 * ------------------------------------------------------------------ */

/* One decoded background pixel at world pixel (wx, wy), inside the
 * location rectangle. Pattern planes come from the CHR cache captured
 * at build time with the location's own banks applied (see
 * crys_ws_build); the palette comes from the frame's capture, so
 * margins fade with the centre. */
static uint32_t crys_ws_pixel(int wx, int wy)
{
    uint8_t pat = s_pat[wy >> 3][wx >> 3];
    int fy = wy & 7, fx = wx & 7;
    uint16_t chr = (uint16_t)(pat * 16 + fy);
    uint8_t lo = s_chr_cache_ok ? s_chr_cache[chr] : cyc_render_frame_chr(chr);
    uint8_t hi = s_chr_cache_ok ? s_chr_cache[chr + 8]
                                : cyc_render_frame_chr((uint16_t)(chr + 8));
    int bit = 7 - fx;
    int v = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
    if (v == 0) return cyc_render_frame_color(0);
    int attr = s_mattr[wy >> 4][wx >> 4];
    return cyc_render_frame_color(attr * 4 + v);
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
    return 0;
}

int crys_ws_compositor(uint32_t *out, int width, int height, int native_x0,
                       int include_native)
{
    (void)include_native;
    if (!s_valid) return 0;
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
    int skip_lo = s_redraw_edges ? 24 : 8;
    int skip_hi = s_redraw_edges ? 240 : 256;
    (void)skip_lo; (void)skip_hi;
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
            if (!decode_col && y < crys_ws_map_rows - 1 &&
                (crys_ws_col_dirty(rel) ||
                 (s_redraw_edges && (rel <= 2 || rel >= 30))))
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
            rowout[x] = crys_ws_pixel((int)wx, wy);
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
