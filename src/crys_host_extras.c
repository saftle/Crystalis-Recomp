/*
 * crys_host_extras.c - Crystalis's game-specific additions to the cycle host.
 *
 * The cycle backend runs this ROM correctly with none of this: the board model,
 * the frame clock and the picture all come from the engine and the cartridge
 * header. What follows is presentation and diagnostics only, and it writes
 * nothing to guest state.
 *
 * ===========================================================================
 * There is no "show MORE of this game" mod, and that is a measured fact
 * ===========================================================================
 *
 * This file previously held two display features. Both were removed, and the
 * reasons are recorded here because the reasoning cost three wrong turns and
 * should not have to cost a fourth:
 *
 * 1. "Overscan removal". The PPU always generates exactly 256x240, so there is
 *    no hidden picture to reveal, and what sits either side of a scanline is
 *    blanking padding in the backdrop colour, not game content (NESdev wiki,
 *    Overscan: "The NES PPU always generates a 256x240 pixel picture" /
 *    "The color of this border is the same as the backdrop color"). That half
 *    is right and is why no feature ever shows this game MORE.
 *
 *    The half that was wrong was reading that as "nothing to build". Emulators
 *    implement overscan as a CROP -- they remove the border and zoom IN, which
 *    is what a video of this game in an emulator actually shows -- and a crop
 *    invents nothing. See "Cropping the overscan" below.
 *
 * 2. "Widescreen". The reconstruction itself worked: it resolved canvas pixels
 *    from the frame's own scroll, nametable, attribute, palette and pattern
 *    state and agreed with the machine's background capture on 396 of 400
 *    frames. But it rendered a margin that TILED THE VISIBLE EDGE THREE TIMES,
 *    because this cartridge's horizontal world is only 256 columns wide:
 *
 *      - The ROM is HORIZONTALLY MIRRORING ($A000 bit 0 set at $B2D3), which
 *        means $2400 ALIASES $2000. Scrolling past column 255 selects the same
 *        physical page, so it cannot reveal different content. That part needs
 *        no gameplay measurement to establish; it follows from the mirroring.
 *      - Measured anyway, by the diagnostic below: over a 2500-frame boot the
 *        game's scroll is x 0..0 and y 0..479. The y range confirms the
 *        mirroring (two nametables stacked vertically); the x range shows there
 *        is no horizontal world to extend.
 *
 *    So a margin computed as (wx >> 8) & 1 reads $2400, which IS $2000, and
 *    each side gets a copy of the visible edge. The sibling project's compositor
 *    has the one thing that prevents this, and it was not applied here:
 *
 *        /* Is this world column one the game can ever display? * /
 *        static int sdb_ws_in_bounds(int wx) { return wx >= SDB_WS_LO && wx < SDB_WS_HI; }
 *
 *    -- the world's bounds are THE GAME'S, and anything outside them is
 *    backdrop. Without that a widescreen feature on a 256-wide world is
 *    necessarily a mirror.
 *
 * A first attempt at the 512-wide claim measured the wrong pair of nametable
 * pages: with horizontal mirroring the two PHYSICAL pages are $2000 and $2800,
 * which are the pair of VERTICAL nametables. Whether they differ says nothing
 * about horizontal extent, and building on it produced the tiling above.
 *
 * IF widescreen is wanted, it has to be done the way Super Mario Bros does it:
 * the world does not fit in the nametable, so the guest's own area parser is
 * re-run in isolation and the world cached, and the margin is drawn from THAT.
 * See docs/research.md for the map-extent question that decides it.
 *
 * ===========================================================================
 * Cropping the overscan -- a CROP, measured off this cartridge's own frames
 * ===========================================================================
 *
 * Mod package: crystalis.overscan-crop, feature "crop-overscan" (off by
 * default). `--crop` is the developer override the host documents: an option is
 * applied after the mods activate, so it wins over the saved selection.
 *
 * WHAT IT IS. The picture the window presents is a rectangle inside the
 * machine's 256x240. Crystalis draws inside a bordered box and leaves leftover
 * tiling outside it; this removes what is outside, and the result is 248x222.
 *
 * WHERE THE FOUR NUMBERS COME FROM. The status bar identifies this layout, and
 * it is the same box on every screen that has one: its blue field is x=12..251
 * with a 4px border, so the box's outer edge is x=8..255, and its bottom border
 * ends at y=225. That fixes three sides at once --
 *
 *     left   8   x=0..7 is outside the box, and is the PPU's left-column fill,
 *                so nothing can ever be drawn there
 *     right  0   the box's border ends at x=255, the last column; the cave wall
 *                runs to the edge and the box closes on it
 *     bottom 14   y=226..239 is outside the box: flat backdrop, then leftover
 *                tiling
 *
 * and the top is 4, from rows 0..3 being a repeating leftover band -- a white
 * stripe with small blue and black notches on a dungeon screen, flat backdrop
 * on others, identical from screen to screen -- with the game's cave art
 * starting at row 4.
 *
 * The rectangle is asymmetric on purpose, and MesenCE's own setting is not the
 * place to copy from: it has to work for every cartridge, so it takes the same
 * amount off every side. Its 8/8/8/8 removes real art here -- 57.4% of the band
 * it removes on a gameplay frame is drawn cave wall, status panel and playfield.
 *
 * WHY THE ASYMMETRY IS NOT A GUESS. "Is this edge blank?" is the wrong question
 * and answering it is what produced a crop that did nothing: the leftover bands
 * are tiled ART, and the left band is backdrop on a dungeon screen and a cream
 * bar on a town screen, so no flatness test finds them. The question that works
 * is "where does the game draw?", and the game's own box answers it. The numbers
 * are held in tools/overscan_crop.py; docs/research.md section 4 has the
 * measurements and tools/overscan_crop.py margin re-derives the margins.
 *
 * WHY IT IS SAFE TO COMPUTE. A crop is a pixel subset, so this writes no guest
 * state and changes no emulation: output(x,y) is input(x+left, y+top), exactly
 * what MesenCE does (Core/NES/NesDefaultVideoFilter.cpp, verified there: the
 * crop of an uncropped frame equals the cropped one in 0 of 53760 pixels).
 *
 * WHY IT LIVES HERE. cyc_host_extras.h's `present` returns the game's own
 * ARGB buffer with its own width and height, the window follows it, and
 * --present-out writes it. That is the whole hook, so no engine patch, no
 * game.toml key and no cycle seed are involved. --screenshot deliberately
 * ignores `present` and stays 256x240, which is correct: it is the
 * co-simulation measurement path and has to stay comparable to MesenCE's
 * frame-by-frame diff.
 * ===========================================================================
 *
 * ===========================================================================
 * What this file actually does
 * ===========================================================================
 *
 *   crop-overscan  (mod feature, off by default) presents the game's own
 *                  rectangle of the picture instead of all 256x240.
 *
 *   --record-input   plays in a window and records what the guest read, as a
 *                    vector replayable with --input. Needed because hand-written
 *                    vectors are guesswork: Crystalis's title screen sits on an
 *                    attract timer and ignores input outside a ~250-frame
 *                    window, and three hand-written attempts to reach gameplay
 *                    all missed it.
 *
 *   --crop WHAT      L:T:R:B pixels, "game" for this cartridge's rectangle, or
 *                    "off". Overrides the mod selection.
 *
 *   CRYS_TRACE=1     prints the game's scroll range, which is the measurement
 *                    that decides whether any "show more of this game" feature
 *                    can mean anything on this cartridge. It runs with no mod
 *                    enabled, so it is always available.
 */

#include "cyc_host_extras.h"
#include "cyc_core.h"
#include "cyc_render.h"
#include "cyc_video.h"

#include "mod_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * State
 * ------------------------------------------------------------------ */

/* The frame counter. Bumped in frame_begin; the recorder stamps every line with
 * it, and it is the index the frame scheduler matches input steps against. */
static long s_frame;

/* Set once from the environment on the first frame. */
static int s_trace;

/*
 * The scroll the game actually used, over every frame it finished.
 *
 * THIS IS THE MEASUREMENT THAT DECIDES WHETHER ANY "SHOW MORE" FEATURE CAN
 * MEAN ANYTHING ON THIS CARTRIDGE, and it was got wrong once before, so the
 * reasoning is here rather than left to be re-derived:
 *
 * The machine displays 256 columns starting at the frame's scroll_x, so a world
 * wider than 256 exists only if the game scrolls past 255 -- i.e. only if it
 * selects the second horizontal nametable via $2000 bit 1. On a horizontally
 * mirrored cart that page is an alias of the first, so even then nothing new
 * appears; the scrolling measurement is what distinguishes "the game never goes
 * there" from "the game goes there and sees the same thing".
 *
 * Read as: x below 256 means the horizontal world is 256 columns and there is no
 * margin worth drawing. y up to 479 means two nametables are stacked vertically,
 * which is what horizontal mirroring looks like and confirms the ROM reading.
 */
static int s_sx_lo = 1 << 30, s_sx_hi = -1;
static int s_sy_lo = 1 << 30, s_sy_hi = -1;
/* Frames whose horizontal scroll went past column 255, and the first such frame.
 * This is the difference between "the game never leaves its first nametable" and
 * "the game scrolls into a second one" -- and whether that second one is a
 * DIFFERENT page or an alias of the first decides if a margin can hold real
 * content at all. Counted rather than inferred from a range, because a single
 * frame at 496 and a steady 300 look identical in a min/max. */
static long s_sx_over;
static long s_sx_over_first = -1;

/* Do the two horizontal nametable pages actually differ? Read straight from the
 * engine's mirroring-aware accessors rather than from CIRAM offsets: whether
 * $2400 is an alias of $2000 is a property of the board model, and guessing it
 * from the mirroring bit is exactly how this file got a "512-wide world"
 * conclusion out of a pair of VERTICAL nametable pages earlier. */
static void crys_probe_pages(void)
{
    int diff = 0;
    for (int i = 0; i < 0x400; i++)
        if (cyc_render_nametable((uint16_t)(0x2000u + i)) !=
            cyc_render_nametable((uint16_t)(0x2400u + i))) diff++;
    fprintf(stderr, "crys: horizontal nametable pages $2000 vs $2400 differ in %d of 1024 bytes%s\n",
            diff, diff ? "" : "   <- ALIASED: the horizontal world is 256 columns");
}

/* ------------------------------------------------------------------ *
 * Overscan crop
 * ------------------------------------------------------------------ *
 *
 * The presented picture is a rectangle inside the machine's 256x240. Crystalis
 * draws inside a bordered box and leaves leftover tiling outside it, and the
 * crop removes exactly that, per side, by the amounts measured below.
 */

/* The picture the PPU always generates. */
#define CRYS_PIC_W 256
#define CRYS_PIC_H 240

/*
 * The crop, measured off the picture and not guessed. Every number here is a
 * place where the game draws nothing, so removing it loses no game content.
 *
 * How each one was established (tools/overscan_crop.py and the frames of the
 * recorded playthrough; docs/research.md section 4 has the full record):
 *
 *   left 8  The status bar's own box -- the thing that identifies this layout --
 *          runs x=12..251 with a 4px border, so its outer edge is x=8..255.
 *          x=0..7 is outside it. That band is also the PPU's own left-column
 *          fill: the background pipeline cannot output a pixel for the first 8
 *          columns of any scanline, so nothing can ever be drawn there.
 *          It reads as a solid cream bar on a town screen and as flat backdrop
 *          on a dungeon screen -- which is why "is the edge blank?" is the
 *          wrong question and "where does the game draw?" is the right one.
 *
 *   right 0 The same box's border ends at x=255, the last column. There is
 *          nothing to take: the playfield's cave wall runs to the edge and the
 *          box closes on it. Cropping here cuts real art.
 *
 *   top 4  Rows 0..3 are a repeating leftover band. On a dungeon screen they
 *          show as a white stripe with small blue and black notches, repeated
 *          identically from one screen to the next; on others they show flat
 *          backdrop. Row 4 is where the game's cave art starts. Four rows is
 *          the depth of that band, not the 8 a symmetric NES crop would take --
 *          rows 4..7 are drawn art.
 *
 *   bottom 14 The status bar's box border ends at y=225, so its outer edge is
 *          y=225. Everything below is outside the box: y=226..236 is flat
 *          backdrop, and y=237..239 is leftover tiling from the playfield.
 *
 * The result is 248x222, and it is asymmetric on purpose. MesenCE's own setting
 * is symmetric because it has to work for every cartridge; this rectangle is
 * this cartridge's, and taking 8 off the right as well would cut the cave wall
 * for nothing.
 */
#define CRYS_CROP_L 8
#define CRYS_CROP_T 4
#define CRYS_CROP_R 0
#define CRYS_CROP_B 14

/* The rectangle in force. All zero is the stock picture, which is also what
 * returning NULL from `present` means, so there is one "off" state. */
static int s_crop_l, s_crop_t, s_crop_r, s_crop_b;

static uint32_t s_crop_buf[CRYS_PIC_W * CRYS_PIC_H];

static const uint32_t *crys_present(void *ctx, int *width, int *height)
{
    (void)ctx;
    int l = s_crop_l, t = s_crop_t, r = s_crop_r, b = s_crop_b;
    if (l + r >= CRYS_PIC_W || t + b >= CRYS_PIC_H) {
        /* A rectangle that leaves nothing: refuse rather than hand the host a
         * zero-sized picture. */
        *width = CRYS_PIC_W;
        *height = CRYS_PIC_H;
        return cyc_frame_argb();
    }

    int w = CRYS_PIC_W - l - r;
    int h = CRYS_PIC_H - t - b;
    if (w == CRYS_PIC_W && h == CRYS_PIC_H) {
        /* Nothing cropped: the machine's own buffer, no copy. */
        *width = w;
        *height = h;
        return cyc_frame_argb();
    }

    const uint32_t *src = cyc_frame_argb();
    for (int y = 0; y < h; y++)
        memcpy(&s_crop_buf[y * w], &src[(y + t) * CRYS_PIC_W + l], (size_t)w * sizeof(uint32_t));

    *width = w;
    *height = h;
    return s_crop_buf;
}

/* ------------------------------------------------------------------ *
 * Recording a played session to a replayable vector
 * ------------------------------------------------------------------ *
 *
 * The `input` callback receives the final NES controller bytes for a frame,
 * after host mapping and before latching, which is exactly what the guest
 * reads. Writing one line per state change produces a vector in the engine's
 * own `--input` schedule format, so the same run can be replayed headless and
 * analysed frame by frame.
 */
static FILE *s_rec;
static uint8_t s_rec_held[2];
static int s_rec_steps;
static char s_rec_path[512];

/* The host's own button names and bits (cyc_host.c parse_buttons), in the order
 * it lists them, so a recorded line reads like a hand-written one and re-parses
 * to the same mask. */
static const char *const CRYS_REC_NAMES[8] = {
    "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT"
};

static void crys_rec_write(uint8_t b, int port)
{
    char names[64];
    size_t k = 0;
    names[0] = '\0';
    for (int i = 0; i < 8; i++) {
        if (!(b & (uint8_t)(0x80u >> i))) continue;
        if (k) names[k++] = '+';
        k += (size_t)snprintf(names + k, sizeof names - k, "%s", CRYS_REC_NAMES[i]);
    }
    /* Port 1 needs no prefix -- that is the format committed vectors use.
     * Port 2 uses the host's own "N:" prefix. */
    fprintf(s_rec, "%ld %s%s\n", s_frame, port ? "2:" : "", k ? names : "-");
    fflush(s_rec);
    s_rec_steps++;
}

static void crys_input(void *ctx, uint8_t buttons[2])
{
    (void)ctx;
    if (!s_rec) return;
    for (int p = 0; p < 2; p++) {
        if (buttons[p] == s_rec_held[p]) continue; /* only state changes */
        s_rec_held[p] = buttons[p];
        crys_rec_write(buttons[p], p);
    }
}

static bool crys_rec_active(void) { return s_rec != NULL; }

/* Closed from the destructor, the only place that runs on a window close as
 * well as on --exit-after. The frame count is only known here and a replay needs
 * it for --frames: getting it wrong silently replays too little or too much of
 * the run, which reads as "the artifact did not reproduce". */
static void crys_rec_close(void)
{
    if (!s_rec) return;
    fprintf(s_rec, "# %ld frames, %d input steps\n", s_frame, s_rec_steps);
    fclose(s_rec);
    s_rec = NULL;
    fprintf(stderr, "crys: recorded %ld frames, %d input steps -> %s\n",
            s_frame, s_rec_steps, s_rec_path);
}

static bool crys_rec_start(const char *path)
{
    snprintf(s_rec_path, sizeof s_rec_path, "%s", path);
    s_rec = fopen(path, "w");
    if (!s_rec) {
        fprintf(stderr, "--record-input: cannot write %s\n", path);
        return false;
    }
    s_rec_held[0] = s_rec_held[1] = 0;
    s_rec_steps = 0;
    fprintf(s_rec,
        "# Crystalis (USA, Europe) - recorded playthrough.\n"
        "#\n"
        "# Written by `nes_game --record-input` from a windowed session. One\n"
        "# \"<frame> <BUTTONS>\" line per state change, absolute state, \"-\" is\n"
        "# release -- the same schedule format `--input` replays, where frame 0\n"
        "# is the first post-power frame. It records exactly the bytes the guest\n"
        "# read each frame, so the replay takes the same path.\n"
        "#\n"
        "# REPLAY IT (the last line of this file has the frame count for\n"
        "# --frames; --ram-init zeros is REQUIRED, not a default):\n"
        "#\n"
        "#     ./build-cycle/nes_game \"roms/Crystalis (USA, Europe).nes\" \\\n"
        "#         --frames <N> --input %s --ram-init zeros\n"
        "#\n"
        "# Crystalis generates dungeons and loot from an RNG in RAM, so a replay\n"
        "# without --ram-init zeros diverges and this vector will not reproduce.\n"
        "#\n", path);
    return true;
}

/* ------------------------------------------------------------------ *
 * Diagnostics
 * ------------------------------------------------------------------ */

/* frame_end, not frame_begin: the frame's own scroll is only settled once the
 * machine has finished the frame, which is exactly what the engine's cyc_render
 * accessors document ("not the game's camera variables, which the game has
 * usually advanced for the next frame by then"). */
static void crys_frame_end(void *ctx)
{
    (void)ctx;
    int y0 = cyc_render_line_scroll_x(0), y1 = cyc_render_line_scroll_x(239);
    int lo = y0 < y1 ? y0 : y1, hi = y0 < y1 ? y1 : y0;
    if (lo < s_sx_lo) s_sx_lo = lo;
    if (hi > s_sx_hi) s_sx_hi = hi;
    if (hi > 255) {
        s_sx_over++;
        if (s_sx_over_first < 0) s_sx_over_first = s_frame;
    }
    int v0 = cyc_render_line_scroll_y(0), v1 = cyc_render_line_scroll_y(239);
    lo = v0 < v1 ? v0 : v1; hi = v0 < v1 ? v1 : v0;
    if (lo < s_sy_lo) s_sy_lo = lo;
    if (hi > s_sy_hi) s_sy_hi = hi;
}

static void crys_frame_begin(void *ctx)
{
    (void)ctx;
    s_frame++;
    static int checked;
    if (!checked) {
        const char *t = getenv("CRYS_TRACE");
        s_trace = t && t[0] && strcmp(t, "0") != 0;
        checked = 1;
    }
}

__attribute__((destructor)) static void crys_report(void)
{
    crys_rec_close();
    if (!s_trace) return;
    int slo = s_sx_hi >= s_sx_lo ? s_sx_lo : 0;
    int shi = s_sx_hi;
    fprintf(stderr, "crys: %ld frames, scroll x %d..%d  y %d..%d\n",
            s_frame, slo, shi,
            s_sy_hi >= s_sy_lo ? s_sy_lo : 0, s_sy_hi);
    fprintf(stderr, "      %ld frames scrolled past column 255%s\n", s_sx_over,
            s_sx_over_first >= 0 ? ", first at frame" : "");
    if (s_sx_over_first >= 0) fprintf(stderr, " %ld\n", s_sx_over_first);
    crys_probe_pages();
}

/* ------------------------------------------------------------------ *
 * Options
 * ------------------------------------------------------------------ */
static const CycHostOption CRYS_OPTIONS[] = {
    { "--record-input", true, "record the played session to FILE as a replayable --input vector" },
    { "--crop", true, "overscan crop as L:T:R:B pixels, \"game\" for this cartridge's, or \"off\"" },
};

/* Parse --crop. "off" is the stock picture; "game" is this cartridge's measured
 * rectangle; anything else is four pixel counts, so a crop can be checked
 * against another emulator's without a rebuild. */
static bool crys_crop_parse(const char *value)
{
    if (!value || !value[0]) {
        fprintf(stderr, "--crop: needs L:T:R:B, \"game\", or \"off\"\n");
        return false;
    }
    if (!strcmp(value, "off") || !strcmp(value, "none")) {
        s_crop_l = s_crop_t = s_crop_r = s_crop_b = 0;
        return true;
    }
    if (!strcmp(value, "game")) {
        s_crop_l = CRYS_CROP_L; s_crop_t = CRYS_CROP_T;
        s_crop_r = CRYS_CROP_R; s_crop_b = CRYS_CROP_B;
        return true;
    }
    int v[4];
    if (sscanf(value, "%d:%d:%d:%d", &v[0], &v[1], &v[2], &v[3]) != 4) {
        fprintf(stderr, "--crop: not L:T:R:B: %s\n", value);
        return false;
    }
    if (v[0] < 0 || v[1] < 0 || v[2] < 0 || v[3] < 0 ||
        v[0] + v[2] >= CRYS_PIC_W || v[1] + v[3] >= CRYS_PIC_H) {
        fprintf(stderr, "--crop: %s leaves no picture\n", value);
        return false;
    }
    s_crop_l = v[0]; s_crop_t = v[1]; s_crop_r = v[2]; s_crop_b = v[3];
    return true;
}

static bool crys_option(void *ctx, const char *name, const char *value)
{
    (void)ctx;
    if (!strcmp(name, "--record-input")) {
        if (!value || !value[0]) {
            fprintf(stderr, "--record-input: needs a file to write\n");
            return false;
        }
        if (crys_rec_active()) crys_rec_close(); /* a second one replaces the first */
        return crys_rec_start(value);
    }
    if (!strcmp(name, "--crop")) {
        /* The host applies options after the mods activate, so this is the
         * documented override rather than a second, competing switch. */
        if (!crys_crop_parse(value)) return false;
        fprintf(stderr, "crys: overscan crop %d:%d:%d:%d -> %dx%d\n",
                s_crop_l, s_crop_t, s_crop_r, s_crop_b,
                CRYS_PIC_W - s_crop_l - s_crop_r, CRYS_PIC_H - s_crop_t - s_crop_b);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ *
 * The overscan crop as a mod feature
 * ------------------------------------------------------------------ */

/* Both ids come from mods/packages/crystalis.overscan-crop/1.0.0/manifest.toml
 * and must be changed together with it. */
#define CRYS_PKG   "crystalis.overscan-crop"
#define CRYS_FEAT  "crop-overscan"

/* Runs before the active plugins, on every activation pass: the stock picture,
 * whatever the selection says. Then the plugin turns it on if it was chosen. */
static void crys_crop_reset(void)
{
    s_crop_l = s_crop_t = s_crop_r = s_crop_b = 0;
}

static void crys_crop_enable(void)
{
    if (!nes_mod_feature_selected(CRYS_PKG, CRYS_FEAT)) return;
    s_crop_l = CRYS_CROP_L;
    s_crop_t = CRYS_CROP_T;
    s_crop_r = CRYS_CROP_R;
    s_crop_b = CRYS_CROP_B;
    fprintf(stderr, "crys: overscan crop on, %dx%d (left %d top %d right %d bottom %d)\n",
            CRYS_PIC_W - CRYS_CROP_L - CRYS_CROP_R,
            CRYS_PIC_H - CRYS_CROP_T - CRYS_CROP_B,
            CRYS_CROP_L, CRYS_CROP_T, CRYS_CROP_R, CRYS_CROP_B);
}

/* ------------------------------------------------------------------ */

static const CycHostExtras CRYS_EXTRAS = {
    .present = crys_present,
    .frame_begin = crys_frame_begin,
    .frame_end = crys_frame_end,
    .input = crys_input,
    .options = CRYS_OPTIONS,
    .option_count = sizeof CRYS_OPTIONS / sizeof CRYS_OPTIONS[0],
    .option = crys_option,
};

const CycHostExtras *cyc_host_extras(void) { return &CRYS_EXTRAS; }

#if defined(_MSC_VER)
#pragma section(".CRT$XCU", read)
static void __cdecl register_crys_mods(void);
__declspec(allocate(".CRT$XCU")) void (__cdecl *register_crys_mods_constructor)(void) = register_crys_mods;
#pragma comment(linker, "/include:register_crys_mods_constructor")
static void __cdecl register_crys_mods(void)
#else
static void register_crys_mods(void) __attribute__((constructor));
static void register_crys_mods(void)
#endif
{
    /* The reset callback runs before the active plugins, so disabling the
     * feature reliably restores the stock picture on every launch -- the
     * reason the runtime has both hooks. Nothing else is registered because
     * this is the only package that ships. */
    nes_mod_register_reset_callback(crys_crop_reset);
    nes_mod_register_activation_plugin("crystalis.overscan-crop", crys_crop_enable);
}