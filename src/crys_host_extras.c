/*
 * crys_host_extras.c - Crystalis's game-specific additions to the cycle host.
 *
 * The cycle backend runs this ROM correctly with none of this: the board model,
 * the frame clock and the picture all come from the engine and the cartridge
 * header. What follows is presentation and diagnostics only, and it writes
 * nothing to guest state.
 *
 * ===========================================================================
 * There is no "show more of this game" mod, and that is a measured fact
 * ===========================================================================
 *
 * This file previously held two display features. Both were removed, and the
 * reasons are recorded here because the reasoning cost three wrong turns and
 * should not have to cost a fourth:
 *
 * 1. "Overscan removal". Wrong twice over. The NES PPU ALWAYS generates exactly
 *    256x240 -- there is no hidden picture to reveal, and what sits either side
 *    of a scanline is blanking padding in the backdrop colour, not game content
 *    (NESdev wiki, Overscan: "The NES PPU always generates a 256x240 pixel
 *    picture" / "The color of this border is the same as the backdrop color").
 *    The direction is also backwards: emulators implement overscan as a CROP,
 *    because a television shows only about 256x224 of the 240 lines, and Mesen's
 *    setting zooms IN. Setting it to zero -- showing the whole picture -- is the
 *    no-overscan state, which is what this host already does by default.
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
 * What this file actually does
 * ===========================================================================
 *
 *   --record-input   plays in a window and records what the guest read, as a
 *                    vector replayable with --input. Needed because hand-written
 *                    vectors are guesswork: Crystalis's title screen sits on an
 *                    attract timer and ignores input outside a ~250-frame
 *                    window, and three hand-written attempts to reach gameplay
 *                    all missed it.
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
};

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
    return false;
}

/* ------------------------------------------------------------------ */

static const CycHostExtras CRYS_EXTRAS = {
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
    /* No mod packages ship yet. The registration hook stays so the first real
     * one is a two-line addition rather than a restructuring -- but an empty
     * registration is not an error, so do not invent one to fill it. */
    (void)register_crys_mods;
}