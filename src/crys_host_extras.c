/*
 * crys_host_extras.c - Crystalis's game-specific additions to the cycle host.
 *
 * The cycle backend runs this ROM correctly with none of this: the board model,
 * the frame clock and the picture all come from the engine and the cartridge
 * header. What follows is presentation and diagnostics only, and it writes
 * nothing to guest state.
 *
 * ===========================================================================
 * Reveal, crop, widen: three questions, and only one of them is closed
 * ===========================================================================
 *
 * 1. "REVEAL" -- is there picture outside the machine's 256x240? NO. The PPU
 *    always generates exactly 256x240, and what sits either side of a scanline
 *    is blanking padding in the backdrop colour, not game content (NESdev wiki,
 *    Overscan: "The NES PPU always generates a 256x240 pixel picture" /
 *    "The color of this border is the same as the backdrop color"). A feature
 *    built on the opposite premise widened the canvas to (256+2n)x(240+2n) and
 *    reconstructed the ring from the nametable: plausible on the title screen,
 *    entirely made up.
 *
 * 2. "CROP" -- which pixels inside 256x240 does the game not use? The shipped
 *    overscan crop: 248x222, measured off the box the game draws inside. See
 *    "Cropping the overscan" below.
 *
 * 3. "WIDEN" -- does the game have more world than 256 columns? YES, on maps
 *    that pan, and this file used to say otherwise. The town after the cave
 *    pans its camera across [-7, 492) = 499 columns against a nametable of 256,
 *    tracking the player at 2 px/frame and clamping at world x 236 going right
 *    and -7 going left (docs/research.md section 4.7). So a wide canvas can show
 *    more of this game than the machine's own 256 columns do, with content the
 *    game itself drew.
 *
 *    The measurement that said otherwise was wrong in a way worth writing down,
 *    because it looked rigorous: it sampled every frame, it used the engine's
 *    mirroring-aware nametable accessor, and it read the game's own scroll -- and
 *    it ran all three over a 2,500-frame BOOT, which never reaches a map that
 *    pans. Two facts got conflated:
 *
 *      - The ROM is HORIZONTALLY MIRRORING ($A000 bit 0 set at $F2D3), so $2400
 *        ALIASES $2000 and the nametable is 256 columns wide. TRUE.
 *      - Therefore the horizontal world is 256 columns wide. NOT TRUE. That is
 *        the nametable's width, not the map's.
 *
 *    The aliasing is precisely why the game pans the way it does: a second
 *    horizontal page would show the same bytes, so scrolling into one is useless
 *    and the only way to pan is to STREAM columns through a 32-tile window. A
 *    margin that reads page (wx >> 8) & 1 is reading a page that does not exist
 *    twice on this board, and TILES THE VISIBLE EDGE -- which is exactly what the
 *    first widescreen attempt did, on 396 of 400 frames whose background
 *    reconstruction was otherwise correct to the pixel.
 *
 *    The guard that would have caught it is the sibling project's, and the rule
 *    that would have caught the boot is the one underneath it:
 *
 *        /* Is this world column one the game can ever display? * /
 *        static int sdb_ws_in_bounds(int wx) { return wx >= SDB_WS_LO && wx < SDB_WS_HI; }
 *
 *    -- the world's bounds are THE GAME'S, and MEASURE THEM ON A MAP THAT PANS.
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
 * WHY IT IS ALSO THE BASE OF A WIDE CANVAS. A wide canvas is not built on the
 * raw 256x240: these eight left columns, four top rows and fourteen bottom rows
 * are leftover tiling and PPU fill, and on a wider frame they would sit at the
 * OUTER EDGE -- the exact artefact this crop exists to remove. So a wide feature
 * is built on 248x222, its aspect widths recomputed from 222 rows rather than 240
 * (16:9 -> 394, 21:9 -> 518, 32:9 -> 790, because the stock widths against a
 * cropped height silently ship 34:9), and the crop is that feature's default
 * state rather than an independent toggle, so "wide, junk edges" is not a
 * reachable combination.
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
 *   CRYS_TRACE=1     the scroll summary -- the quick answer to "does this
 *                    cartridge have a world wider than its window".
 *   CRYS_TRACE=2     the same, per frame and over all 240 scanlines, as CSV.
 *                    This is the level that actually answers it: over the
 *                    recorded route the camera holds one value for 140 frames
 *                    and then walks, so a min/max says nothing about the range.
 *   CRYS_TRACE=3     the per-scanline scroll of the frames named in
 *                    CRYS_TRACE_ROWS -- how the frame's three bands are seen,
 *                    including the one that is NOT a camera: the status bar,
 *                    pinned by the MMC3 IRQ handler's mid-frame $2006/$2005.
 *
 *   All three run with no mod enabled, so they are always available.
 */

#include "cyc_host_extras.h"
#include "cyc_core.h"
#include "cyc_mod.h"
#include "cyc_png.h"
#include "cyc_render.h"
#include "cyc_video.h"

#include "mod_runtime.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * State
 * ------------------------------------------------------------------ */

/* The frame counter. Bumped in frame_begin; the recorder stamps every line with
 * it, and it is the index the frame scheduler matches input steps against. */
static long s_frame;

/* Set once from the environment on the first frame. 1 = the summary, 2 = every
 * frame as a CSV line (frame, scroll x min/max, scroll y min/max over all 240
 * rows), which is what settles WHERE a scroll past column 255 happens rather
 * than only how often. */
static int s_trace;
static FILE *s_trace_csv;
/* CRYS_TRACE=3: the per-scanline scroll of the frames named in CRYS_TRACE_ROWS.
 * WHICH BAND carries a scroll matters -- the game splits the frame mid-scanline
 * (research section 9) and rows with the background masked report whatever the
 * last $2005 write left in the PPU's address latches, which is not a camera. */
static FILE *s_rows;
static long s_rows_at[64];
static int s_rows_n;

/*
 * The scroll the game actually used, over every frame it finished.
 *
 * THE CAMERA'S RANGE IS THE MEASUREMENT THAT DECIDES WHETHER A WIDE CANVAS CAN
 * SHOW MORE OF THIS GAME, and it was got wrong twice before, so the reasoning is
 * here rather than left to be re-derived:
 *
 * The machine displays 256 columns starting at the frame's scroll_x. A map wider
 * than that exists only if the game's CAMERA MOVES, and it moves only on a map
 * that pans. So the question is never "does the scroll exceed 255" -- on this
 * board it cannot, because $2400 aliases $2000 and a second page would show the
 * same bytes -- it is "how far does the camera travel, and where does it stop".
 *
 * Read as: x at or below 0 on a screen that never moves means that screen is
 * drawn in screen space (title, menus, naming, dungeon) and says nothing about
 * the map. x that CLIMBS and then holds is a camera clamp, and the range across
 * two clamps is the world's own bound. y up to 479 means two nametables are
 * stacked vertically, which is what horizontal mirroring looks like and confirms
 * the ROM reading.
 *
 * The level-1 summary cannot answer this on its own: over the recorded route the
 * camera holds world x 273 for 140 consecutive frames and then walks down, so a
 * min/max and a "first frame past 255" line both read as one steady value. That
 * is what CRYS_TRACE=2 is for.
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

/* Do this cartridge's two HORIZONTAL nametables name the same physical page?
 *
 * Read through the engine's mirroring-aware accessors rather than from CIRAM
 * offsets: whether $2400 aliases $2000 is a property of the board model, and
 * inferring it from the mirroring bit is how this file once reached a "512-column
 * world" out of a pair of VERTICAL nametables.
 *
 * They DO alias, and that is a limit on the MACHINE rather than on the
 * cartridge's content: hw_cart_ciram_a10() takes CIRAM A10 from v bit 11 when the
 * cartridge mirrors horizontally, so bit 10 -- the horizontal page bit -- is
 * dropped on reads and on writes alike. 256 columns is a hardware ceiling on every
 * screen this board can produce.
 *
 * AN EARLIER VERSION OF THIS COMMENT drew a conclusion from the same byte
 * comparison and was wrong twice over. It read the alias as "the map is streamed
 * through a window", which is a fact about the CAMERA presented as a fact about
 * the MAP -- measured first on a boot that never reaches a map which pans, then
 * corrected on the town only to be re-broken by reading a camera range of 0..511 as
 * a 512-column world. A played traversal of the whole town settled it: the camera
 * occupies 0..257 and then WRAPS, stepping 22, 20, ... 0 and jumping to 510 before
 * descending again, so the map is one nametable wide and its two ends meet.
 *
 * The world's extent belongs to docs/research.md and tools/world_extent.py. It is
 * not settled here at exit time from one byte comparison. */
static void crys_probe_pages(void)
{
    int diff = 0;
    for (int i = 0; i < 0x400; i++)
        if (cyc_render_nametable((uint16_t)(0x2000u + i)) !=
            cyc_render_nametable((uint16_t)(0x2400u + i))) diff++;
    fprintf(stderr, "crys: $2000 vs $2400 differ in %d of 1024 bytes%s\n",
            diff, diff ? "" : "   <- ALIASED: one horizontal page, so 256 columns is the limit");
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
 * returning the engine's buffer unchanged means, so there is one "off" state. */
static int s_crop_l, s_crop_t, s_crop_r, s_crop_b;
/* -1 = nobody said on the command line. Nothing turns the crop on by itself now
 * that the wide canvas is gone, so this only records whether --crop was given,
 * which crys_crop_reset() uses to tell an explicit "off" from an untouched
 * default. */
static int s_crop_explicit = -1;

static void crys_crop_apply(int l, int t, int r, int b)
{
    s_crop_l = l; s_crop_t = t; s_crop_r = r; s_crop_b = b;
}

static uint32_t s_crop_buf[CYC_VIDEO_MAX_WIDTH * CRYS_PIC_H];

static const uint32_t *crys_present(void *ctx, int *width, int *height)
{
    (void)ctx;
    /* THE ENGINE'S PICTURE, ALWAYS. This is the only place the widescreen
     * compositor runs and the only place the presented width is decided --
     * cyc_render_present() is what calls it -- and BOTH the window (cyc_sdl.c)
     * and --present-out (cyc_host.c) take present() over cyc_render_present().
     * Asking for the native frame directly, as this used to, would therefore
     * bypass a compositor silently and hand back a 256-column picture from an
     * 854-column window. */
    int w = 0, h = 0;
    const uint32_t *src = cyc_render_present(&w, &h);
    if (!src || w <= 0 || h <= 0) {
        *width = CRYS_PIC_W;
        *height = CRYS_PIC_H;
        return cyc_frame_argb();
    }

    int l = s_crop_l, t = s_crop_t, r = s_crop_r, b = s_crop_b;
    if (!l && !t && !r && !b) {          /* nothing cropped: the engine's buffer */
        *width = w;
        *height = h;
        return src;
    }
    if (l + r >= w || t + b >= h) {
        /* A rectangle that leaves nothing: refuse rather than hand the host a
         * zero-sized picture. */
        *width = w;
        *height = h;
        return src;
    }

    /* Repacked, not a pointer into the canvas: the host copies what this returns
     * as a dense width*height block, and the canvas's rows are canvas_width
     * apart, so handing back the canvas with a different width would shear.
     *
     * THE LEFT CROP IS MEASURED FROM THE NATIVE BLOCK, NOT FROM THE CANVAS. The
     * eight columns being removed are the native picture's own leftmost eight --
     * the PPU's left-column fill -- and on a wide canvas they sit in the MIDDLE of
     * the canvas with the margin either side of them. Clipping them off the
     * canvas prefix instead removes eight columns of margin, leaves the fill
     * inside the presented picture, and makes the margins asymmetric: measured,
     * 127 and 135 at 21:9 where both should be 135.
     *
     * Two segments per row, because the columns being dropped are a hole rather
     * than a prefix. That is also why the canvas is the presented width PLUS the
     * eight: the block has to be able to hold them for the compositor to paint
     * and the machine to copy back into. */
    int nx0 = cyc_render_native_origin(w);
    int cut = nx0 + l;                     /* canvas column just past the fill */
    int keep_head = nx0;                   /* the margin to its left, kept */
    int keep = w - cut - r;                /* the native rest + trailing margin */
    if (keep_head < 0) keep_head = 0;
    if (cut < keep_head) cut = keep_head;
    if (keep < 0) keep = 0;
    if (keep <= 0) { *width = w; *height = h; return src; }
    int cw = keep_head + keep, ch = h - t - b;
    for (int y = 0; y < ch; y++) {
        const uint32_t *row = src + (size_t)(y + t) * w;
        uint32_t *dst = &s_crop_buf[(size_t)y * cw];
        if (keep_head) memcpy(dst, row, (size_t)keep_head * sizeof(uint32_t));
        memcpy(dst + keep_head, row + cut + r, (size_t)keep * sizeof(uint32_t));
    }
    *width = cw;
    *height = ch;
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
 * usually advanced for the next frame by then").
 *
 * CRYS_TRACE=2 walks ALL 240 rows rather than rows 0 and 239. The game splits
 * the scroll mid-frame (research section 9: the MMC3 IRQ handler at $F443 writes
 * $2006/$2005 during the frame), so two rows are two of several bands -- and the
 * question this answers is "can the machine DISPLAY world column N", which is a
 * question about every row that carries background, not about two of them. */
/* Per-frame work for the widescreen feature, once a frame.
 *
 * There is nothing left to learn: the world cache is gone, because the world it
 * was standing in for does not exist (see the header above). What remains is the
 * diagnostic dump and nothing else, and it runs here rather than in the
 * compositor so that --present-every, which only presents some frames, cannot
 * make the capture stale.
 *
 * This used to be where the cache was learned, and the note that said so is
 * worth keeping in one line: learning per-frame and composing per-presentation
 * are different jobs, and conflating them made the seam gate measure the stride
 * instead of the reconstruction. */
static void crys_frame_end(void *ctx)
{
    (void)ctx;
    int xlo = 1 << 30, xhi = -(1 << 30), ylo = 1 << 30, yhi = -(1 << 30);
    if (s_trace >= 2) {
        for (int y = 0; y < 240; y++) {
            int sx = cyc_render_line_scroll_x(y), sy = cyc_render_line_scroll_y(y);
            if (sx < xlo) xlo = sx;
            if (sx > xhi) xhi = sx;
            if (sy < ylo) ylo = sy;
            if (sy > yhi) yhi = sy;
        }
        fprintf(s_trace_csv, "%ld,%d,%d,%d,%d\n", s_frame, xlo, xhi, ylo, yhi);
    }
    if (s_rows) {
        for (int i = 0; i < s_rows_n; i++) {
            if (s_rows_at[i] != s_frame) continue;
            for (int y = 0; y < 240; y++)
                fprintf(s_rows, "%ld,%d,%d,%d,%02X,%X\n", s_frame, y,
                        cyc_render_line_scroll_x(y), cyc_render_line_scroll_y(y),
                        cyc_render_line_mask(y), cyc_render_line_bg_table(y));
        }
    }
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
        s_trace = t && t[0] ? atoi(t) : 0;
        if (s_trace >= 2) {
            const char *p = getenv("CRYS_TRACE_CSV");
            if (!p || !p[0]) p = "crys_scroll.csv";
            s_trace_csv = fopen(p, "w");
            if (s_trace_csv)
                fprintf(s_trace_csv, "frame,sx_lo,sx_hi,sy_lo,sy_hi\n");
            else
                fprintf(stderr, "CRYS_TRACE=2: cannot write %s\n", p);
        }
        if (s_trace >= 3) {
            const char *p = getenv("CRYS_TRACE_ROWS");
            const char *o = getenv("CRYS_TRACE_CSV");
            if (!o || !o[0]) o = "crys_rows.txt";
            s_rows = fopen(o, "w");
            if (p && s_rows) {
                char *end;
                long v = strtol(p, &end, 10);
                while (*p && s_rows_n < 64) {
                    if (s_rows_n) p = end;
                    if (!*p) break;
                    v = strtol(p, &end, 10);
                    if (end == p) break;
                    s_rows_at[s_rows_n++] = v;
                    while (*end == ',' || *end == ' ') end++;
                    p = end;
                }
            }
            if (!s_rows) fprintf(stderr, "CRYS_TRACE=3: cannot write %s\n", o);
        }
        checked = 1;
    }

}

__attribute__((destructor)) static void crys_report(void)
{
    crys_rec_close();
    if (s_trace_csv) { fclose(s_trace_csv); s_trace_csv = NULL; }
    if (s_rows) { fclose(s_rows); s_rows = NULL; }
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
        s_crop_explicit = 1;
        crys_crop_apply(0, 0, 0, 0);
        return true;
    }
    if (!strcmp(value, "game")) {
        s_crop_explicit = 1;
        crys_crop_apply(CRYS_CROP_L, CRYS_CROP_T, CRYS_CROP_R, CRYS_CROP_B);
        return true;
    }
    int v[4];
    if (sscanf(value, "%d:%d:%d:%d", &v[0], &v[1], &v[2], &v[3]) != 4) {
        fprintf(stderr, "--crop: not L:T:R:B: %s\n", value);
        return false;
    }
    if (v[0] < 0 || v[1] < 0 || v[2] < 0 || v[3] < 0 ||
        v[0] + v[2] >= CYC_VIDEO_MAX_WIDTH || v[1] + v[3] >= CRYS_PIC_H) {
        fprintf(stderr, "--crop: %s leaves no picture\n", value);
        return false;
    }
    s_crop_explicit = 1;
    crys_crop_apply(v[0], v[1], v[2], v[3]);
    return true;
}

/* The host's own flags. `--widescreen` used to be here and is gone with the
 * feature: there is no off-screen world on this cartridge to widen into, and a
 * wide canvas whose margins are backdrop is the pillarbox the engine already
 * draws without being asked. See docs/research.md section 4.7. */
static const CycHostOption CRYS_OPTIONS[] = {
    { "--record-input", true, "record the played session to FILE as a replayable --input vector" },
    { "--crop", true, "overscan crop as L:T:R:B pixels, \"game\" for this cartridge's, or \"off\"" },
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
    if (!strcmp(name, "--crop")) {
        /* The host applies options after the mods activate, so this is the
         * documented override rather than a second, competing switch. */
        if (!crys_crop_parse(value)) return false;
        fprintf(stderr, "crys: overscan crop %d:%d:%d:%d -> %dx%d\n",
                s_crop_l, s_crop_t, s_crop_r, s_crop_b,
                CRYS_PIC_W - s_crop_l - s_crop_r,
                CRYS_PIC_H - s_crop_t - s_crop_b);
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
    crys_crop_apply(0, 0, 0, 0);
}

static void crys_crop_enable(void)
{
    if (!nes_mod_feature_selected(CRYS_PKG, CRYS_FEAT)) return;
    crys_crop_apply(CRYS_CROP_L, CRYS_CROP_T, CRYS_CROP_R, CRYS_CROP_B);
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
    /* The reset callbacks run before the active plugins, so disabling a feature
     * reliably restores the stock picture on every launch -- the reason the
     * runtime has both hooks. */
    nes_mod_register_reset_callback(crys_crop_reset);
    nes_mod_register_activation_plugin(CRYS_PKG, crys_crop_enable);

}