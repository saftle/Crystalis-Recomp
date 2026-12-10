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
 * 3. "WIDEN" -- does the game have more world than 256 columns? YES, and it
 *    took three passes and a played walk through the whole town to establish
 *    it, in three directions. What finally settled it was the GAME'S OWN
 *    WRITES: the map is wider than the screen, and the game STREAMS the map's
 *    columns into the 32-column nametable as the camera walks -- one column
 *    every four frames, one tile of travel, in the direction of travel
 *    (docs/research.md section 19.2). (Superseded in mechanism by section 23:
 *    the shipped feature decodes the whole location from ROM at the absolute
 *    camera and renders the margins from that; the paragraphs below are the
 *    strip-era record.)
 *
 *    The nametable is therefore a WINDOW onto a stationary map, and a wide
 *    canvas shows more of that map beside the character. The margin's art is
 *    the MACHINE'S OWN PIXELS, copied out of the frame as the camera passes
 *    over them, and the map's position is COUNTED rather than read: the
 *    scroll's nine bits name a cylinder, and reading it put the town's house
 *    on the far side of the canvas, mirrored (research section 20.1).
 *
 *    The wrong answers are worth keeping, because each was a fact about the
 *    WINDOW read as a fact about the MAP:
 *
 *      - "the horizontal world is 256 columns", measured on a 2,500-frame
 *        BOOT, which never reaches a map that pans.
 *      - "a camera range of [-7, 492) is 499 columns of world", which was
 *        written into three files. The camera WRAPS; that is all the range
 *        says.
 *      - "the game does not stream the map", measured on a run whose camera
 *        stood still.
 *
 *    THE RULE THAT CATCHES ALL THREE: a camera or scroll range is a statement
 *    about the window, never about the map. See docs/research.md sections 18,
 *    19 and 20, and src/crys_ws.c for the model.
 *
 *    Two things about the map's geometry still hold and are not contradicted:
 *    the cartridge cannot ADDRESS a second horizontal page (`ciram_index()`
 *    builds the CIRAM address from v bits 0-9 plus `hw_cart_ciram_a10()`, and
 *    HW_MIRROR_HORIZONTAL takes A10 from v bit 11 -- so bit 10, the horizontal
 *    page bit, is DROPPED on reads and on writes), and the game's own screen
 *    builder is a rectangle drawer whose destination stride is HARD-CODED to
 *    32. **Both are about the NAMETABLE.** They are why the map has to be
 *    streamed through a 32-column window, not why it is 32 columns wide.
 *
 * See docs/research.md sections 19 and 20 for the measurements, and section 21
 * for the design history and the engine contract.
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
 *   audio            band-limited synthesis is this title's sound: declared
 *                    as the default below (a saved [Audio] Synthesis key
 *                    wins over it) and requested at power-on, where
 *                    CRYS_AUDIO_SYNTH=legacy|boxcar keeps the A/B path.
 *                    Presentation of the audio stream only; the guest's
 *                    APU state and timing are untouched.
 *
 *   picture filters  the CRT/composite filter and the pixel-art upscaler
 *                    (src/crys_display.c and friends), the last stage of
 *                    the present chain, over whatever the crop or
 *                    widescreen presented. Presentation only.
 *
 *   All three run with no mod enabled, so they are always available.
 */

#include "cyc_host_extras.h"
#include "cyc_core.h"
#include "cyc_mod.h"
#include "retro_presentation/png.h"
#include "cyc_render.h"
#include "cyc_video.h"

#include "crys_cheats.h"
#include "crys_demo.h"
#include "crys_demo_ui.h"
#include "crys_diorama.h"
#include "crys_flicker.h"
#include "crys_display.h"
#include "crys_recon.h"
#include "crys_ws.h"

#include "mod_runtime.h"
#include "recomp_runtime_ui.h"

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

/* The widescreen feature's activation, defined further down. The diagnostic
 * below needs it: the map is only learned while the feature is on, so a
 * diagnostic that did not turn it on would report an empty world and call it
 * agreement. */
static void crys_ws_enable(void);

/* The widescreen feature's own state (src/crys_ws.c).
 *
 * s_ws_on is whether the feature is installed at all -- the mod's activation
 * plugin sets it, and the reset callback clears it. The world's map LINE TEST
 * and the seam gate live in crys_ws.c; what is here is the host's side of
 * them: when the gate's verdict is taken, and when the compositor is called. */
static int s_ws_on;
static int s_ws_wide;   /* a wide aspect was chosen: the crop's left hole must
                         * not be taken (see crys_present) */
static int s_ws_width;
/* Requested PPU-overclock lines, re-applied at power_on (cyc_power_on
 * clears the engine's extra-timing state after the mod activated). */
static int s_oc_lines;
#define CRYS_OC_MAX 262   /* what cyc_set_extra_scanlines accepts */
static void crys_oc_apply(int lines);   /* defined with power_on below */

/* redraw_edges option (manifest default on): paint the entering-edge art
 * columns from the decode. Mirrored into crys_ws.c via its setter. */
static int s_ws_redraw_edges = 1;

/* CRYS_CHR_OUT=<path> with CRYS_CHR_FRAME=<n> writes the 8 KB CHR address
 * space, as the cartridge's current mapping presents it, for that frame.
 *
 * The frame log has no CHR section -- its "cart" blob is the cartridge's 8 KB of
 * battery RAM, not its 128 KB of CHR ROM -- and the CHR bank registers live in
 * the mapper, not in RAM, so the mapping cannot be recovered from a RAM dump
 * either. The reference reconstruction in tools/screen_identity.py needs the
 * pattern bytes, so this is how it gets them. */
static FILE *s_chr_out;
static long s_chr_frame = -1;

/* CRYS_WS_EXPAND=<frame> asks the GAME'S OWN map expansion for the columns
 * the camera has not reached yet.
 *
 * The game expands the map's column into the $6000 window and the drawer
 * copies it into the nametable.  The expansion reads the camera from $34 and
 * $36, so asking it for a column is a matter of setting those and calling it.
 *
 * The engine's isolated scope makes that safe: between
 * cyc_mod_isolate_begin() and cyc_mod_isolate_end() the machine is a scratch
 * copy, and the scope end restores it bit for bit -- CPU, RAM, work RAM, CHR
 * RAM, PPU, APU, mapper -- so the game's time line is exactly as if nothing
 * ran.  The guest never sees the call. */
static int s_ws_expand_at = -1;
static FILE *s_ws_expand_out;

/* CRYS_WS_RECON=<frame> reports the SEAM GATE's verdict for that frame: how
 * many pixels of the map strip disagree with the machine's own background
 * capture at the camera's own position, and how many were compared.
 *
 * It is a diagnostic that CAN fail. The comparison is made at the frame's end,
 * before that frame's fill, so it compares the picture against what earlier
 * frames put in the strip -- which is the only comparison that says anything.
 * Re-running it after the fill would compare the strip against the picture it
 * was just filled from, which agrees by construction and would report a green
 * that means nothing.
 *
 * The capture is the background taken BEFORE the sprite mux, so a player sprite
 * in the picture is not counted as a disagreement. */
static long s_ws_recon_at = -1;
/* The reconstruction's running score, over every frame it is measured on. */
static long s_recon_frames, s_recon_bad, s_recon_n;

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

static const uint32_t *crys_present_base(void *ctx, int *width, int *height)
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

    /* Sprite-limit removal (src/crys_flicker.c): redraw the native
     * block from the background capture plus every attempted sprite.
     * Returns src unchanged when the feature is off. Runs before the
     * crop below repoints at the same w/h, so both paths (stock hole
     * crop, wide canvas) see the redrawn native picture. */
    src = crys_flicker_stamp(src, w, h);

    /* Diorama (src/crys_diorama.c): re-present the 240-row picture as a
     * tilted-floor scene. Runs here, before the crop below, because
     * the scene samples the full playfield rows 0-191; its own
     * bottom-band restore keeps the status bar the machine's. */
    src = crys_diorama_present(src, &w, &h);

    int l = s_crop_l, t = s_crop_t, r = s_crop_r, b = s_crop_b;
    /* WIDESCREEN: NEVER TAKE THE LEFT HOLE. The hole deletes native
     * cols 0..7 from the middle of the canvas on the theory that they
     * are PPU fill. With the widescreen compositor those columns carry
     * decoded world (the stripe paint), so deleting them cuts a moving
     * 8px slice out of the world at the seam -- measured: a door eaten
     * progressively as it crossed, formed on both sides (live capture
     * f2609-2642). The canvas is no longer allocated +8 for the hole
     * (see crys_ws_enable), and l stays 0 on gate-declined frames too,
     * so the presented width never flips. */
    if (s_ws_wide) l = 0;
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
     * than a prefix. (This hole-taking path serves the stock-aspect crop
     * only: while a wide aspect is chosen, l is forced to 0 above and the
     * canvas IS the presented width, no +8.) */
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

/* The window's actual present call: the game's own stack first (the crop
 * and widescreen's canvas, above), then the picture filters (CRT/composite
 * and the pixel-art upscaler, src/crys_display.c) when their features are
 * on. Each stage returns its input unchanged whenever it declines, so
 * with both filter features off this is exactly crys_present_base. */
static const uint32_t *crys_present(void *ctx, int *width, int *height)
{
    const uint32_t *p = crys_present_base(ctx, width, height);
    return crys_display_present(p, width, height);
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
void crys_rec_close(void)
{
    if (!s_rec) return;
    fprintf(s_rec, "# %ld frames, %d input steps\n", s_frame, s_rec_steps);
    fclose(s_rec);
    s_rec = NULL;
    fprintf(stderr, "crys: recorded %ld frames, %d input steps -> %s\n",
            s_frame, s_rec_steps, s_rec_path);
}

bool crys_rec_start(const char *path)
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
 * The location decode is learned here, every frame (not only presented
 * ones, so --present-every cannot make the capture stale): crys_ws_learn
 * snapshots the latch scroll and flags, rebuilds the decoded cache when
 * they change, ages the margin-sprite records, and the gate comparison
 * runs against this frame's captured state. The seam gate's verdict is
 * taken here too, while that capture still exists.
 *
 * Learning per-frame and composing per-presentation are different jobs,
 * and conflating them made the old seam gate measure the stride instead
 * of the reconstruction. */
static void crys_frame_end(void *ctx)
{
    (void)ctx;
    crys_demo_frame_end();
    /* Armed cheat freezes land here, once a frame, whether or not the
     * frame was presented (src/crys_cheats.c; the one unit that writes
     * guest RAM). */
    crys_cheats_frame_end();
    /* THE WIDESCREEN FEATURE'S WORLD.
     *
     * The map is learned on EVERY frame, not on presented ones: a map learned
     * from some frames has holes in it, and a hole in the map is backdrop
     * where there should be map.
     *
     * It is learned only while the feature is on, because it is only the
     * feature that needs it, and a feature that is off should cost nothing.
     *
     * And the seam gate's verdict is taken HERE, while the background capture
     * the gate compares against still exists: the host composes the picture
     * after the frame is over, and by then the capture is gone. The compositor
     * reads the verdict later. */
    if (s_ws_on) {
        crys_ws_learn();
        crys_ws_gate();
        if (getenv("CRYS_WS_CAM_TRACE")) {
            long mx = 0, my = 0;
            crys_ws_position(&mx, &my);
            int wlo = 0, whi = 0, wtot = 0;
            crys_ws_world_fill(&wlo, &whi, &wtot);
            int seen = 0;
            crys_ws_gate_diff(&seen);
            fprintf(stderr, "FRAME %ld pannable=%d gate_ok=%d conflicts=%ld "
                            "map_x=%ld map_y=%ld known=%d (w%d e%d) seen=%d "
                            "raw_sy=%d sy0=%d\n", s_frame,
                    crys_ws_pannable(), crys_ws_gate_ok, crys_ws_conflicts, mx, my,
                    wtot, wlo, whi, seen, cyc_render_line_scroll_y(0),
                    cyc_render_line_scroll_y(0) % 240);
        }
        /* The camera decides whether this screen is pannable, and a pannable
         * screen is the only one worth widening. */
        crys_ws_track_camera(cyc_render_line_scroll_x(0));
    }

    /* THE GAME'S OWN MAP EXPANSION, called for the columns the camera has not
     * reached.  This is the experiment that decides whether the map ahead can
     * be had at all: the expansion is the game's own decoder, so if it can be
     * called for a column ahead, the margin can carry the map ahead -- drawn by
     * the game itself, so it cannot be wrong about the art. */
    if (s_ws_expand_at >= 0 && s_frame == s_ws_expand_at) {
        uint8_t game[32];
        for (int i = 0; i < 32; i++) game[i] = cyc_mod_peek(0x6000 + i);
        if (s_ws_expand_out) {
            fprintf(s_ws_expand_out, "GAME");
            for (int i = 0; i < 32; i++) fprintf(s_ws_expand_out, " %02X", game[i]);
            fprintf(s_ws_expand_out, "\n");
        }
        int ok_count = 0;
        /* THE SWEEP: ask the expansion for a (camera X, camera Y) and record
         * what it produces.  $34 is the camera's X and $36 its Y (research
         * 22.10), and the expansion reads both.  The oracle is the frame log:
         * every column the game ever drew is in it, so a swept output that
         * matches a column the game drew at a DIFFERENT camera position is
         * the map ahead, produced by the game's own decoder. */
        /* Which variable, over which values, produces a DIFFERENT map row?
         * The oracle is the frame log: every row the game ever drew is in it,
         * with the camera at the time.  A swept output that matches a row the
         * game drew at a DIFFERENT camera position is the map ahead, produced
         * by the game's own decoder. */
        /* THE FEATURE'S OWN QUESTION, asked directly.
         *
         * The expansion produces a ROW: 32 tiles, the map's row for 32
         * columns.  The machine's own nametable holds the map's row for the
         * camera's 32 columns.  So:
         *
         *   - at the camera's own position, the expansion's output must equal
         *     the machine's nametable row, tile for tile;
         *   - one group east, it must equal that row SHIFTED BY ONE TILE, and
         *     the tile that falls off the end is NEW -- the map ahead.
         *
         * CRYS_WS_EXPAND_ROW=<var> sweeps that byte over CRYS_WS_EXPAND_X0 ..
         * _XN and reports, for each value, how the output compares with the
         * machine's own nametable rows.  CRYS_WS_EXPAND_OFF is added to the
         * value before the call, so the shift can be measured. */
        const char *rowv = getenv("CRYS_WS_EXPAND_ROW");
        const char *e;
        if (rowv && rowv[0]) {
            int rv = (int)strtol(rowv, NULL, 16);
            int off = 0;
            if ((e = getenv("CRYS_WS_EXPAND_OFF"))) off = atol(e);
            int rx0 = 0, rxn = 256;
            if ((e = getenv("CRYS_WS_EXPAND_X0"))) rx0 = atol(e);
            if ((e = getenv("CRYS_WS_EXPAND_XN"))) rxn = atol(e);
            /* the machine's own nametable rows, as the frame drew them */
            uint8_t nt[30][32];
            for (int r = 0; r < 30; r++)
                for (int i = 0; i < 32; i++)
                    nt[r][i] = cyc_render_frame_nametable((uint16_t)(0x2000 + r * 32 + i));
            /* CRYS_WS_EXPAND_FIX="36=240" pins other bytes before the sweep. */
            const char *fx = getenv("CRYS_WS_EXPAND_FIX");
            int faddr = -1, fval = 0;
            if (fx && fx[0]) {
                faddr = (int)strtol(fx, NULL, 16);   /* the address is hex */
                const char *eq = strchr(fx, '=');
                if (eq) fval = (int)strtol(eq + 1, NULL, 0);   /* the value is decimal */
                fprintf(stderr, "crys: pinning $%02X = %d (0x%02X)\n",
                        (unsigned)faddr, fval, (unsigned)fval);
            }
            for (int x = rx0; x < rx0 + rxn; x++) {
                if (!cyc_mod_isolate_begin()) break;
                CycModRegs regs;
                cyc_mod_regs(&regs);
                if (faddr >= 0) cyc_mod_poke((uint16_t)faddr, (uint8_t)fval);
                cyc_mod_poke((uint16_t)rv, (uint8_t)(x + off));
                bool ok = cyc_mod_call(0xEB91, &regs);
                uint8_t buf[32];
                for (int i = 0; i < 32; i++) buf[i] = cyc_mod_peek(0x6000 + i);
                /* INSIDE the scope the live accessors read the SCRATCH: the
                 * expansion's own attribute writes and its own CHR bank switch
                 * are both in effect here, and both are what the margin needs. */
                uint8_t attr[64];
                for (int i = 0; i < 64; i++)
                    attr[i] = cyc_render_nametable((uint16_t)(0x23C0 + i));
                uint8_t chr_full[8192];
                for (int i = 0; i < 8192; i++)
                    chr_full[i] = cyc_render_chr((uint16_t)i);
                cyc_mod_isolate_end();
                {
                    char path[256];
                    int a31 = 0x08;
                    const char *fx = getenv("CRYS_WS_EXPAND_FIX");
                    if (fx && fx[0]) {
                        const char *eq = strchr(fx, '=');
                        a31 = eq ? (int)strtol(eq + 1, NULL, 0) : 0x08;
                    }
                    snprintf(path, sizeof path, "tmp/ws-fix/chr_a%d_r%03d.bin",
                             (a31 & 0x80) ? 1 : 0, x);
                    FILE *f = fopen(path, "wb");
                    if (f) { fwrite(chr_full, 1, 8192, f); fclose(f); }
                }
                if (s_ws_expand_out) {
                    fprintf(s_ws_expand_out, "%02X %d", (unsigned)x, ok ? 1 : 0);
                    for (int i = 0; i < 32; i++)
                        fprintf(s_ws_expand_out, " %02X", buf[i]);
                    for (int i = 0; i < 64; i++)
                        fprintf(s_ws_expand_out, " %02X", attr[i]);
                    for (int i = 0; i < 8; i++)
                        fprintf(s_ws_expand_out, " %02X", chr_full[i * 1024]);
                    fprintf(s_ws_expand_out, "\n");
                }
            }
            fprintf(stderr, "crys: swept $%02X over %d..%d with the offset %d\n",
                    (unsigned)rv, rx0, rx0 + rxn - 1, off);
            fprintf(stderr, "crys: the machine's own nametable rows are in the "
                            "sweep file's companion\n");
            goto crys_expand_done;
        }

        /* THE PLACEMENT GATE.  The expansion's row is the map's row for a
         * screen; where that row sits in the machine's own picture IS the
         * placement, and the gate finds it rather than an argument.
         *
         * The expansion's 32 tiles are the map's columns; the machine's own
         * nametable holds the screen's 32 columns; so the expansion's tile i
         * is the nametable's column i, and the question is only WHICH ROW and
         * WHICH SCREEN the expansion was asked for.
         *
         * So: render the expansion's row for a range of $36 and for the three
         * areas, and find the (row, area) whose pixels match the machine's own
         * picture at the camera's own position. */
        if (getenv("CRYS_WS_EXPAND_PLACE")) {
            static uint32_t cap[256 * 240];
            if (!cyc_render_background(cap)) {
                fprintf(stderr, "crys: no background capture\n");
                goto crys_expand_done;
            }
            int sx = cyc_render_line_scroll_x(0);
            int best = -1, besty = -1, besta = -1, bestx = -1;
            for (int area = 0; area < 3; area++) {
                for (int y = 0; y < 256; y++) {
                    if (!cyc_mod_isolate_begin()) break;
                    CycModRegs regs;
                    cyc_mod_regs(&regs);
                    cyc_mod_poke(0x0031, (uint8_t)(area == 0 ? 0x08 :
                                                    (area == 1 ? 0x88 : 0x08)));
                    cyc_mod_poke(0x0036, (uint8_t)y);
                    bool ok = cyc_mod_call(0xEB91, &regs);
                    uint8_t tiles[32], attrb[8];
                    for (int i = 0; i < 32; i++) tiles[i] = cyc_mod_peek(0x6000 + i);
                    for (int i = 0; i < 8; i++) attrb[i] = cyc_mod_peek((uint16_t)(0x6080 + i));
                    uint32_t row_px[8 * 256];
                    if (ok) crys_recon_tilerow(row_px, 256, tiles, 32, attrb, (y >> 3) & 3, 0);
                    cyc_mod_isolate_end();
                    if (!ok) continue;
                    /* WHERE IN THE MACHINE'S PICTURE IS THIS ROW?
                     *
                     * The row is 256 pixels wide and the picture is 256 pixels
                     * wide, so the row cannot be placed inside the picture: the
                     * picture shows the nametable SCROLLED, so the two overlap
                     * over part of the row only.  So compare the row against the
                     * picture at every horizontal offset, over the overlap, and
                     * the offset that wins IS the placement. */
                    /* THE PICTURE IS THE NAMETABLE SCROLLED, so the row's
                     * column x is at the picture's column x + dx AND ITS
                     * PIXEL IS SHIFTED by the scroll's fine X within the tile.
                     * The row's pixel p of column x is the picture's pixel
                     * (p + fine) & 7 of column (x + fine) / 8 -- so the
                     * comparison has to shift the row's pixels too. */
                    int fine = sx & 7;
                    for (int dx = -255; dx < 256; dx++) {
                        int lo = dx < 0 ? -dx : 0;
                        int hi = 256 - (dx > 0 ? dx : 0);
                        if (hi <= lo) continue;
                        for (int py = 0; py < 240 - 8; py++) {
                            int same = 0;
                            for (int ly = 0; ly < 8; ly++)
                                for (int x = lo; x < hi; x++) {
                                    int sp = (ly + fine) & 7;
                                    /* the row's column x is 8 pixels wide, and
                                     * the scroll's fine X says which of them
                                     * the picture shows */
                                    if (row_px[sp * 256 + x * 8 + ((x + fine) & 7)] ==
                                        cap[(py + ly) * 256 + dx + x]) same++;
                                }
                            if (same > best) {
                                best = same; besty = y; besta = area; bestx = dx;
                            }
                        }
                    }
                }
            }
            fprintf(stderr, "crys: the expansion's row best matches the machine's "
                            "own picture: %d of 2048 pixels, at $36 = %d, the "
                            "area %d, the fine X %d (the scroll's X is %d)\n",
                    best, besty, besta, bestx, sx);
            goto crys_expand_done;
        }

        /* THE VERIFICATION.  Render the expansion's row and find where it
         * matches the machine's own picture.
         *
         * The expansion emits the map's row as 32 tile indices; the renderer
         * turns them into pixels with the LIVE CHR and palette (so the
         * expansion's own bank switch is in effect) and the attributes from
         * the machine's own attribute table.  If the result matches the
         * machine's own background capture, then the tiles, the CHR, the
         * palette and the attributes are all right -- and the row is the map's
         * row, at the right place.
         *
         * CRYS_WS_EXPAND_VERIFY=1 sweeps $36 and reports, for each value, the
         * best match against the picture. */
        if (getenv("CRYS_WS_EXPAND_VERIFY")) {
            static uint32_t cap[256 * 240];
            if (!cyc_render_background(cap)) {
                fprintf(stderr, "crys: no background capture\n");
                goto crys_expand_done;
            }
            for (int y = 0; y < 256; y++) {
                if (!cyc_mod_isolate_begin()) break;
                CycModRegs regs;
                cyc_mod_regs(&regs);
                cyc_mod_poke(0x0036, (uint8_t)y);
                /* the scratch's nametable page BEFORE the call, so the call's
                 * own writes can be found */
                uint8_t before[1024];
                for (int i = 0; i < 1024; i++)
                    before[i] = cyc_render_nametable((uint16_t)(0x2000 + i));
                bool ok = cyc_mod_call(0xEB91, &regs);
                uint8_t tiles[32];
                for (int i = 0; i < 32; i++) tiles[i] = cyc_mod_peek(0x6000 + i);
                /* the machine's own attribute bytes, for each map row */
                uint8_t attr[30][8];
                for (int r = 0; r < 30; r++)
                    for (int g = 0; g < 8; g++)
                        attr[r][g] = cyc_render_nametable((uint16_t)(0x23C0 + (r >> 2) * 8 + g));
                /* WHAT DID THE CALL WRITE INTO THE NAMETABLE? */
                {
                    int n = 0;
                    for (int i = 0; i < 1024; i++)
                        if (cyc_render_nametable((uint16_t)(0x2000 + i)) != before[i]) n++;
                    /* AND WHERE ARE THE ATTRIBUTES?  The machine's own attribute
                     * table for the map's row r is 8 bytes; look for those 8
                     * bytes anywhere in the machine's scratch state. */
                    uint8_t zp[256], win[256];
                    for (int i = 0; i < 256; i++) zp[i] = cyc_mod_peek((uint16_t)i);
                    for (int i = 0; i < 256; i++) win[i] = cyc_mod_peek((uint16_t)(0x6000 + i));
                    for (int r = 0; r < 30; r++) {
                        uint8_t want[8];
                        for (int g = 0; g < 8; g++) want[g] = attr[r][g];
                        for (int base = 0; base < 256; base++) {
                            int ok = 1;
                            for (int g = 0; g < 8; g++)
                                if (zp[base + g] != want[g]) { ok = 0; break; }
                            if (ok)
                                fprintf(stderr, "crys: $36 = %3d -> the map's row %d's "
                                                "attribute bytes are at the zero "
                                                "page's $%02X\n", y, r, base);
                            ok = 1;
                            for (int g = 0; g < 8; g++)
                                if (win[base + g] != want[g]) { ok = 0; break; }
                            if (ok)
                                fprintf(stderr, "crys: $36 = %3d -> the map's row %d's "
                                                "attribute bytes are at $%04X\n",
                                        y, r, 0x6000 + base);
                        }
                    }
                    fprintf(stderr, "crys: $36 = %3d -> the call wrote %d bytes of "
                                    "the nametable\n", y, n);
                }
                cyc_mod_isolate_end();
                if (!ok) continue;
                /* THE CHAIN.  The expansion's row is rendered with the
                 * machine's own attributes, and compared with the machine's
                 * OWN nametable row rendered the same way.  If they agree, the
                 * expansion's row IS the map's row, with the right attributes,
                 * the right CHR and the right palette.  The machine's own row
                 * is then checked against the machine's own PICTURE, so the
                 * chain from the expansion to the picture is closed. */
                uint32_t exp_px[8 * 256], nt_px[8 * 256], nt2_px[8 * 256];
                int best = -1, bestr = -1;
                for (int r = 0; r < 30; r++) {
                    crys_recon_tilerow(exp_px, 256, tiles, 32, attr[r], r, 0);
                    uint8_t ntr[32];
                    for (int c = 0; c < 32; c++)
                        ntr[c] = cyc_render_nametable((uint16_t)(0x2000 + r * 32 + c));
                    crys_recon_tilerow(nt_px, 256, ntr, 32, attr[r], r, 0);
                    int same = 0;
                    for (int i = 0; i < 8 * 256; i++) if (exp_px[i] == nt_px[i]) same++;
                    if (same > best) { best = same; bestr = r; }
                }
                /* and the machine's own nametable row against the picture */
                int picbest = -1, picr = -1, picy = -1;
                for (int r = 0; r < 30; r++) {
                    uint8_t ntr[32];
                    for (int c = 0; c < 32; c++)
                        ntr[c] = cyc_render_nametable((uint16_t)(0x2000 + r * 32 + c));
                    crys_recon_tilerow(nt2_px, 256, ntr, 32, attr[r], r, 0);
                    for (int py = 0; py < 240 - 8; py++) {
                        int same = 0;
                        for (int ly = 0; ly < 8; ly++)
                            for (int x = 0; x < 256; x++)
                                if (nt2_px[ly * 256 + x] == cap[(py + ly) * 256 + x]) same++;
                        if (same > picbest) { picbest = same; picr = r; picy = py; }
                    }
                }
                fprintf(stderr, "crys: $36 = %3d -> the expansion's row is the "
                                "map's row %d (%d of 2048 pixels equal the "
                                "machine's own row); that row against the picture: "
                                "%d of 2048 at the picture's row %d\n",
                        y, bestr, best, picbest, picy);
            }
            goto crys_expand_done;
        }

        /* THE MAP AHEAD, dumped: the expansion's row for an AREA, with its own
         * tiles AND its own attributes, read inside the isolated scope.
         *
         * CRYS_WS_EXPAND_AHEAD=<$31>  sweeps $36 and writes, per row:
         *   32 tile indices from $6000, 8 attribute bytes from $6080.
         * The oracle (tools/ws_expand_oracle.py) checks them against the rows
         * and the attribute bytes the game drew later. */
        const char *ah = getenv("CRYS_WS_EXPAND_AHEAD");
        if (ah && ah[0]) {
            int a31 = (int)strtol(ah, NULL, 16);
            int ay0 = 0, ayn = 256;
            if ((e = getenv("CRYS_WS_EXPAND_Y0"))) ay0 = atol(e);
            if ((e = getenv("CRYS_WS_EXPAND_YN"))) ayn = atol(e);
            for (int y = ay0; y < ay0 + ayn; y++) {
                if (!cyc_mod_isolate_begin()) break;
                CycModRegs regs;
                cyc_mod_regs(&regs);
                cyc_mod_poke(0x0031, (uint8_t)a31);
                cyc_mod_poke(0x0036, (uint8_t)y);
                bool ok = cyc_mod_call(0xEB91, &regs);
                uint8_t tiles[32], attrb[8];
                for (int i = 0; i < 32; i++) tiles[i] = cyc_mod_peek(0x6000 + i);
                for (int i = 0; i < 8; i++) attrb[i] = cyc_mod_peek((uint16_t)(0x6080 + i));
                cyc_mod_isolate_end();
                if (!ok) continue;
                if (s_ws_expand_out) {
                    fprintf(s_ws_expand_out, "%02X", (unsigned)y);
                    for (int i = 0; i < 32; i++)
                        fprintf(s_ws_expand_out, " %02X", tiles[i]);
                    for (int i = 0; i < 8; i++)
                        fprintf(s_ws_expand_out, " %02X", attrb[i]);
                    fprintf(s_ws_expand_out, "\n");
                }
            }
            fprintf(stderr, "crys: dumped the area $%02X's rows\n", (unsigned)a31);
            goto crys_expand_done;
        }

        /* A two-variable sweep: poke two RAM bytes at a time and record what
         * the expansion produces.  CRYS_WS_EXPAND_V1 / _V2 name the bytes,
         * CRYS_WS_EXPAND_X0 / _XN the first's values and _Y0 / _YN the
         * second's. */
        int v1 = 0x31, v2 = 0x34, x0 = 0, xn = 256, y0 = 0, yn = 256;
        if ((e = getenv("CRYS_WS_EXPAND_V1"))) v1 = (int)strtol(e, NULL, 16);
        if ((e = getenv("CRYS_WS_EXPAND_V2"))) v2 = (int)strtol(e, NULL, 16);
        if ((e = getenv("CRYS_WS_EXPAND_X0"))) x0 = atol(e);
        if ((e = getenv("CRYS_WS_EXPAND_XN"))) xn = atol(e);
        if ((e = getenv("CRYS_WS_EXPAND_Y0"))) y0 = atol(e);
        if ((e = getenv("CRYS_WS_EXPAND_YN"))) yn = atol(e);
        for (int y = y0; y < y0 + yn; y++) {
            for (int x = x0; x < x0 + xn; x++) {
                if (!cyc_mod_isolate_begin()) {
                    fprintf(stderr, "crys: cannot open an isolated scope\n");
                    break;
                }
                CycModRegs regs;
                cyc_mod_regs(&regs);
                cyc_mod_poke((uint16_t)v1, (uint8_t)y);
                cyc_mod_poke((uint16_t)v2, (uint8_t)x);
                bool ok = cyc_mod_call(0xEB91, &regs);
                uint8_t buf[32];
                for (int i = 0; i < 32; i++) buf[i] = cyc_mod_peek(0x6000 + i);
                cyc_mod_isolate_end();
                if (ok) ok_count++;
                if (s_ws_expand_out) {
                    fprintf(s_ws_expand_out, "%02X %02X %d", (unsigned)x,
                            (unsigned)y, ok ? 1 : 0);
                    for (int i = 0; i < 32; i++)
                        fprintf(s_ws_expand_out, " %02X", buf[i]);
                    fprintf(s_ws_expand_out, "\n");
                }
            }
        }
        fprintf(stderr, "crys: the expansion answered for %d of %d calls\n",
                ok_count, xn * yn);
    }

    /* The gate's verdict, for the frame named by CRYS_WS_RECON.
     *
     * This is the comparison that was actually made -- the strip against the
     * machine's own background capture, at the camera's own position, BEFORE
     * this frame's fill. It is a number that can be wrong: if the map position
     * is counted wrongly, the strip holds a different map's art and the
     * disagreement count rises. A diagnostic that cannot fail is not a
     * diagnostic. */
    if (s_ws_recon_at >= 0) {
        /* measured on every frame when the diagnostic is on */
        static uint32_t recon[256 * 240];
        static uint32_t cap[256 * 240];
        if (cyc_render_background(cap)) {
            crys_recon_playfield(recon, 256, 240, 0, 0);   /* 0,0 = per line */
            for (int y = 0; y < 192; y++)
                for (int x = 8; x < 256; x++) {   /* the PPU's 8 left columns are its own */
                    s_recon_n++;
                    if (recon[y * 256 + x] != cap[y * 256 + x]) s_recon_bad++;
                }
            s_recon_frames++;
        }
    }
    if (s_ws_recon_at >= 0 && s_frame == s_ws_recon_at + 1) {
        int seen = 0;
        int bad = crys_ws_gate_diff(&seen);
        fprintf(stderr, "crys: the map strip against the machine's own background: "
                        "%d of %d pixels differ\n", bad, seen);
        int lo = 0, hi = 0, tot = 0;
        crys_ws_world_fill(&lo, &hi, &tot);
        fprintf(stderr, "crys: the map holds %d columns: %d west of the view, "
                        "%d east\n", tot, lo, hi);

        /* THE RECONSTRUCTION, against the machine's own background capture. */
        {
            static uint32_t recon[256 * 240];
            static uint32_t cap[256 * 240];
            if (cyc_render_background(cap)) {
                /* SEARCH for the origin: the accessors are not directly
                 * usable (research §4.11.1), so the reconstruction is scored
                 * over a range of candidate origins and the best is reported.
                 * This is the experiment that pins the convention. */
                int sx = cyc_render_line_scroll_x(0);
                int sy = cyc_render_line_scroll_y(0);
                int best = 1 << 30, bh = 0, bv = 0;
                for (int dh = -16; dh <= 16; dh++) {
                    for (int dv = -8; dv <= 8; dv++) {
                        crys_recon_playfield(recon, 256, 240, sx + dh, sy + dv);
                        int bad2 = 0;
                        for (int y = 0; y < 192; y += 2)
                            for (int x = 0; x < 256; x += 2)
                                if (recon[y * 256 + x] != cap[y * 256 + x]) { bad2++; }
                        if (bad2 < best) { best = bad2; bh = dh; bv = dv; }
                    }
                }
                crys_recon_playfield(recon, 256, 240, sx + bh, sy + bv);
                int n = 0, bad2 = 0;
                for (int y = 0; y < 192; y++)
                    for (int x = 0; x < 256; x++) {
                        n++;
                        if (recon[y * 256 + x] != cap[y * 256 + x]) bad2++;
                    }
                fprintf(stderr, "crys: the reconstruction against the machine's own "
                                "background: %d of %d pixels differ (%.2f%%)\n",
                        bad2, n, 100.0 * bad2 / n);
                fprintf(stderr, "crys: the origin is scroll_x %+d and scroll_y %+d "
                                "(the accessors said %d and %d)\n",
                        bh, bv, sx, sy);
                {
                    /* dump the two, and a map of where they differ */
                    char nm[256];
                    static uint32_t diff[256 * 240];
                    snprintf(nm, sizeof nm, "tmp/ws-fix/recon_%05ld.png", s_frame);
                    rp_png_write_argb(nm, recon, 256, 240, 256);
                    snprintf(nm, sizeof nm, "tmp/ws-fix/cap_%05ld.png", s_frame);
                    rp_png_write_argb(nm, cap, 256, 240, 256);
                    for (int i = 0; i < 256 * 240; i++)
                        diff[i] = (i % 256 < 192 && recon[i] != cap[i]) ? 0xFFFFFFFFu : 0xFF000000u;
                    snprintf(nm, sizeof nm, "tmp/ws-fix/diff_%05ld.png", s_frame);
                    rp_png_write_argb(nm, diff, 256, 240, 256);
                }
            } else {
                fprintf(stderr, "crys: no background capture to compare against\n");
            }
        }
    }
    if (s_chr_out && s_frame == s_chr_frame) {
        for (int a = 0; a < 0x2000; a++) {
            uint8_t b = cyc_render_chr((uint16_t)a);
            fputc(b, s_chr_out);
        }
        fclose(s_chr_out);
        s_chr_out = NULL;
    }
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

    crys_expand_done: ;
}

static void crys_frame_begin(void *ctx)
{
    (void)ctx;
    /* Replay feeds inputs here, after the host's input commit and before
     * the frame runs (src/crys_demo.c). */
    crys_demo_frame_begin();
    s_frame++;
    /* The presented width follows the camera: a pannable screen is wide, and
     * everything else is presented exactly as it always was. A width request is
     * applied after the present and before the next picture is built, so this is
     * one frame ahead of the decision -- invisible, and the alternative is to
     * change the canvas size in the middle of a frame. */
    /* The presented width does NOT follow the camera.
     *
     * The sibling project asks for a FIXED width once, when the feature is
     * enabled, and never changes it again -- and that is not tidiness. The
     * window is created at the size of the first picture it is given, and the
     * engine only resizes the window when the SETTINGS change, so a picture
     * that changes size afterwards is scaled into a window of the old size: the
     * picture is squashed and the rows the new texture was not written into
     * show as whatever was in the memory. It is the junk in the bottom half of
     * a capture, and it is why the width used to be asked for every frame.
     *
     * So the width is asked for once, when the feature is enabled, and the
     * camera's pannability decides only whether the MARGIN is painted: a
     * screen that is not a map gets no margin, and the canvas stays the same
     * size for the whole run. */
    static int checked;
    if (!checked) {
        /* CRYS_WS_RECON=<frame> reports the seam gate's verdict for that frame.
         * The background capture has to be ON for the gate to compare against,
         * and the frame's own nametable/palette/CHR window has to be captured
         * too: at a frame boundary the live accessors return the NEXT frame's
         * map, because a game writes them in vblank. */
        const char *rw = getenv("CRYS_WS_RECON");
        if (rw && rw[0]) {
            cyc_render_capture_frame_state(true);
            s_ws_recon_at = atol(rw);
            cyc_render_capture_background(true);
            /* The feature has to be ON for the map to be learned at all, and a
             * diagnostic that reported an empty world as "no disagreement"
             * would be reporting agreement. */
            crys_ws_enable();
        }
        const char *ew = getenv("CRYS_WS_EXPAND");
        if (ew && ew[0]) {
            s_ws_expand_at = atol(ew);
            cyc_render_capture_frame_state(true);
            cyc_render_capture_background(true);
            const char *eo = getenv("CRYS_WS_EXPAND_OUT");
            if (eo && eo[0]) {
                s_ws_expand_out = fopen(eo, "w");
                if (!s_ws_expand_out)
                    fprintf(stderr, "CRYS_WS_EXPAND_OUT: cannot write %s\n", eo);
            }
        }
        const char *co = getenv("CRYS_CHR_OUT");
        if (co && co[0]) {
            const char *cf = getenv("CRYS_CHR_FRAME");
            s_chr_frame = cf && cf[0] ? atol(cf) : 0;
            s_chr_out = fopen(co, "wb");
            if (!s_chr_out) fprintf(stderr, "CRYS_CHR_OUT: cannot write %s\n", co);
        }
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
    crys_display_report();
    crys_cheats_report();
    crys_demo_close();
    crys_flicker_report();
    if (s_recon_frames)
        fprintf(stderr, "crys: the reconstruction over %ld frames: %ld of %ld pixels "
                        "differ (%.3f%%)\n", s_recon_frames, s_recon_bad, s_recon_n,
                100.0 * s_recon_bad / s_recon_n);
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
 * The widescreen feature
 * ------------------------------------------------------------------ */

/* Mod package: crystalis.widescreen, feature "widescreen" (off by default).
 *
 * WHAT IT DOES. The presented picture is wider than the machine's 256x240, and
 * the side margins carry more of the LOCATION -- the grid of 256x240 screens
 * the camera pans across (docs/research.md section 23). The host decodes the
 * current location from ROM (metatile screens through the tileset tables,
 * with the game's flag-alternative substitution) and renders it at the
 * camera's absolute position, so the margins show the map ahead of the
 * camera as well as behind it. Outside the location rectangle is solid black:
 * the clip is the fallback, and inventing map there would be worse than
 * nothing (see the header above and research sections 19-23 for the three
 * times this question was answered wrongly before the game's own writes
 * settled it).
 *
 * THE CENTRE IS THE MACHINE'S OWN PICTURE, copied verbatim, so the middle of a
 * wide frame is pixel-for-pixel the unmodded game. The guest is never touched.
 *
 * WHY IT IS BUILT ON THE CROP. The 4 top rows and 14 bottom rows are
 * leftover tiling; on a wider frame they would sit at the outer edge, which
 * is the exact artefact the crop exists to remove. (The 8 left columns are
 * different in wide mode: they carry decode-painted world, so the hole is
 * never taken -- see crys_present.) So this feature applies the crop
 * ITSELF, and the two features share an exclusive group: a companion left
 * as its own feature is enabled on its own and does nothing, which looks
 * exactly like a feature that does not exist. The sibling project paid
 * for that twice.
 *
 * THE WIDTHS ARE THE CROPPED ONES. 394 / 518 / 790, computed from 222 rows. The
 * engine's own modes (426 / 560 / 854) are the 240-row figures and would
 * silently ship 34:9 against a cropped picture. The CANVAS is the presented
 * width: the crop's old eight-column hole in its middle is never taken
 * while a wide aspect is chosen (see crys_present -- deleting those columns
 * cut a moving slice of decoded world out of the seam).
 */
#define CRYS_WS_PKG  "crystalis.widescreen"
#define CRYS_WS_FEAT "widescreen"

/* The aspects the feature can present.
 *
 * "stock" is not a widening: it is the CROP with no wide margins, which is
 * what a player who wants this feature's crop but not its margins asked for.
 * It is a sentinel rather than a width: with no wide canvas there is no
 * middle for anything to sit in. The compositor is not installed for it
 * at all. */
static const struct { const char *name; int presented; } CRYS_WS_ASPECTS[] = {
    { "stock", 0 },
    { "16:9", 394 },
    { "21:9", 518 },
    { "32:9", 790 },
};

/* The manifest's default aspect, used when no option value has been committed
 * or the one that was is not one we have. A feature that is enabled and shows
 * nothing is indistinguishable from a feature that is broken. */
#define CRYS_WS_DEFAULT_WIDTH 394


/* The compositor. The engine hands it a canvas of `width` x 240, already black,
 * with the native picture and the column it starts at. It paints the native
 * picture in the middle -- byte for byte, which is the whole claim -- and the
 * neighbours in the margins.
 *
 * The margins are the decoded location at the displayed scroll (see
 * crys_ws.c): native cols 0..7 are decode-painted too (the PPU left-fill
 * fetch flickers mid-stream), and art cols are repainted only where the
 * gate found the streamer late. Outside the location rectangle is solid
 * black; the canvas has no vertical room, so the world above/below is
 * clipped, never wrapped. */
static int crys_ws_paint(uint32_t *out, int width, int height, int native_x0,
                         const uint32_t *native, void *user)
{
    (void)user;
    if (!native || width <= 0 || height <= 0) return 0;

    /* Paint the world. The seam gate's verdict was taken at the frame's end,
     * where the background capture it compares against exists; a frame that
     * failed it is not painted, and the engine pillarboxes the native picture
     * exactly as it does today -- so title screens, menus and scene changes
     * fall back for free instead of growing garbage. */
    /* PANNABILITY NO LONGER GATES THE MARGIN. The strip era needed it
     * (only a panning camera proved a map screen); the decode subsumes it:
     * a 1x1 location clips to backdrop by itself, and a screen whose
     * nametable is not its location's decode fails the gate. Keeping the
     * pannable latch here suppressed correct margins indefinitely after a
     * state load into a stationary camera (no drift, never classified
     * pannable) — measured on a windowed capture (research section 23.8).
     * The latch still exists for the CAM trace diagnostic. */
    if (getenv("CRYS_WS_GATE_TRACE")) {
        static long q;
        if (q++ < 40)
            fprintf(stderr, "PAINT w=%d x0=%d pannable=%d gate_ok=%d\n",
                    width, native_x0, crys_ws_pannable(), crys_ws_gate_ok);
    }
    /* A frame the gate declines is a frame with NO MARGIN, not a frame with
     * the stock picture. Returning 0 here makes the engine pillarbox, which
     * changes the presented width -- and a picture that changes width for a
     * frame is the flash this feature must not have. The margin is simply
     * backdrop, and the picture in the middle is the machine's own, exactly
     * as it is on every other frame. */
    if (!crys_ws_gate_ok) {
        for (int y = 0; y < 240 && y < height; y++) {
            uint32_t *row = out + (size_t)y * width;
            for (int x = 0; x < width; x++) {
                int off = x - native_x0;
                if (off >= 0 && off < 256) continue;
                row[x] = 0xFF000000u;   /* solid black outside the
                                           * location, as everywhere */
            }
        }
        /* Native cols 8..255 only: cols 0..7 are the PPU left-fill --
         * on a declined frame there is no decode to replace them with,
         * and copying the fill through left a cream stripe between the
         * black margin and the picture (measured on a live capture f2569, a 1x1
         * interior where the gate always declines). Solid black, like
         * every other outside area. */
        for (int y = 0; y < 240 && y < height; y++) {
            uint32_t *row = out + (size_t)y * width + native_x0;
            for (int i = 0; i < 8; i++) row[i] = 0xFF000000u;
            memcpy(row + 8, native + (size_t)y * 256 + 8,
                   248 * sizeof(uint32_t));
        }
        return 1;
    }
    crys_ws_compositor(out, width, height, native_x0, 0);

    /* The native picture back over the middle. Columns 0..7 are the PPU
     * left-fill fetch, which flickers during horizontal scrolls
     * (streaming column mid-write; visible in stock too); the compositor
     * has painted the decoded world there instead, seamlessly continuous
     * with the west margin and the native art at column 8. With
     * redraw-edges on, the entering-edge art columns (8..23 / 240..255)
     * also stay decoded on every frame: the streamer writes the
     * entering NT column a frame late at the art edge, eating a few
     * pixels on pans; in steady state decode and native agree there,
     * so this changes only transient frames. */
    {
        /* Per-tile-column copy (map rows): copy native cols whose tile
         * column is NOT decode-painted this frame -- stripe tile 0 never,
         * edge tiles 1-2/30-31 only when redraw-edges is off, and any
         * streamer-late column (gate-detected, however deep the lag
         * runs) stays decode. Status band always copies cols 8..255. */
        for (int y = 0; y < 240 && y < height; y++) {
            uint32_t *dst = out + (size_t)y * width + native_x0;
            const uint32_t *src = native + (size_t)y * 256;
            /* Status band AND the last map row copy native cols 8..255:
             * the scanline IRQ switches CHR banks a line early, so the
             * machine renders the last map row from status-band banks
             * and the decode would be wrong there (see crys_ws.c). */
            if (y >= crys_ws_map_rows - 1) {
                memcpy(dst + 8, src + 8, 248 * sizeof(uint32_t));
                continue;
            }
            for (int rel = 1; rel < 32; rel++) {
                int decode_col = crys_ws_col_dirty(rel) ||
                    (s_ws_redraw_edges && (rel <= 2 || rel >= 30)) ||
                    crys_ws_decode_row(y);
                if (!decode_col) {
                    /* Native copy, except pixels the sprite paint
                     * wrote (ownership: a part the machine culled in
                     * a clean centre column must show continuously,
                     * not flash with the dirty-column cadence --
                     * measured on a live capture eyeball parts). keep_native
                     * still wins (machine sprite / UI / bank content
                     * over a painted pixel). */
                    for (int px = 0; px < 8; px++) {
                        int off = rel * 8 + px;
                        if (crys_ws_keep_native(off, y) ||
                            !crys_ws_spr_painted(off, y))
                            dst[off] = src[off];
                    }
                } else {
                    /* Decode-painted column: still keep the machine's
                     * pixel where a sprite covers it or the world pixel
                     * falls outside the location rectangle (no decode
                     * exists there). Per pixel: a column can straddle
                     * the rectangle edge (measured: col 255). */
                    for (int px = 0; px < 8; px++) {
                        int off = rel * 8 + px;
                        if (crys_ws_keep_native(off, y))
                            dst[off] = src[off];
                    }
                }
            }
        }
    }
    return 1;
}

/* Read the options and install the compositor. CRYS_WIDE overrides the
 * aspect, for the headless A/B, the way the sibling's SDB_WIDE does: an
 * environment override is what makes a measurement possible at all without
 * editing the launcher's saved selection. */
static void crys_ws_enable(void)
{
    char aspect[32] = "";
    int presented = -1;                 /* -1 = nothing chosen yet */
    const char *env = getenv("CRYS_WIDE");
    if (env && env[0]) {
        for (size_t i = 0; i < sizeof CRYS_WS_ASPECTS / sizeof CRYS_WS_ASPECTS[0]; i++)
            if (!strcmp(env, CRYS_WS_ASPECTS[i].name)) presented = CRYS_WS_ASPECTS[i].presented;
    }
    if (presented < 0 && nes_mod_option_value(CRYS_WS_PKG, CRYS_WS_FEAT, "aspect",
                                               aspect, sizeof aspect)) {
        for (size_t i = 0; i < sizeof CRYS_WS_ASPECTS / sizeof CRYS_WS_ASPECTS[0]; i++)
            if (!strcmp(aspect, CRYS_WS_ASPECTS[i].name)) presented = CRYS_WS_ASPECTS[i].presented;
    }
    /* No committed value, or one we do not have: use the manifest's default
     * rather than doing nothing. A feature that is enabled and shows a plain
     * 256-column picture is indistinguishable from a feature that is broken, and
     * the launcher will not have written a value for an option the user never
     * touched. */
    if (presented < 0) presented = CRYS_WS_DEFAULT_WIDTH;

    /* redraw_edges: manifest default is on; CRYS_REDRAW_EDGES=0|1 overrides
     * for headless A/B the way CRYS_WIDE overrides the aspect. */
    s_ws_redraw_edges = 1;
    {
        char re[16] = "";
        const char *renv = getenv("CRYS_REDRAW_EDGES");
        if (renv && renv[0]) s_ws_redraw_edges = strcmp(renv, "0") != 0;
        else if (nes_mod_option_value(CRYS_WS_PKG, CRYS_WS_FEAT, "redraw_edges",
                                       re, sizeof re))
            s_ws_redraw_edges = strcmp(re, "off") != 0;
    }
    crys_ws_set_redraw_edges(s_ws_redraw_edges);

    crys_crop_apply(CRYS_CROP_L, CRYS_CROP_T, CRYS_CROP_R, CRYS_CROP_B);

    s_ws_wide = (presented > 0);
    if (presented == 0) {
        /* STOCK: the crop, and no wide margins. The compositor is not
         * installed at all, so the picture is the machine's own and the crop is
         * the crop's own present callback -- exactly what the overscan-crop
         * feature does. The width goes back to the stock 256, which is what
         * the reset callback left it at. */
        cyc_video_set_mode(NES_VIDEO_STOCK);
        cyc_video_request_width(256);
        s_ws_on = 0;
        crys_ws_sprites_set_enabled(0);
        return;
    }

    /* No +8: the canvas used to be presented+8 so the crop
     * could delete the native fill columns from its middle. With the
     * stripe painted from the decode those columns are world art and
     * must reach the presented picture (see crys_present), so the
     * canvas IS the presented width. */
    s_ws_width = presented;
    /* THE WIDTH, REQUESTED ONCE, AND NEVER CHANGED AGAIN.
     *
     * The sibling project asks for a fixed width once, when the feature is
     * enabled, and never touches it again -- and that is not tidiness. The
     * window is created at the size of the first picture it is given, and the
     * engine only resizes the window when the SETTINGS change, so a picture
     * that changes size afterwards is scaled into a window of the old size: the
     * picture is squashed and the rows the new texture was not written into
     * show as whatever was in the memory. That is the junk in the bottom half
     * of a capture, and it is why the width used to be asked for every frame,
     * following the camera.
     *
     * So the width is asked for here, once. The camera's pannability decides
     * only whether the MARGIN is painted: a screen that is not a map gets no
     * margin, and the canvas stays the same size for the whole run.
     *
     * A fixed width rather than a named mode: the mode computes its width from
     * 240 rows, and a cropped picture is shorter than that. And
     * request_width() clears the mode, so the mode is re-asserted first and the
     * width asked for after it -- the sibling project's order, and the reason
     * for it. */
    cyc_video_set_mode(NES_VIDEO_STOCK);
    cyc_video_request_width(s_ws_width);
    /* The seam gate compares the reconstruction with the machine's own
     * background capture, so the capture has to be ON. It is taken during the
     * frame and is what the gate reads at the frame's end. */
    cyc_render_capture_background(true);
    /* AND THE FRAME'S OWN NAMETABLE, PALETTE AND CHR.
     *
     * This is the other half, and it is the one the gate silently depended on.
     * Without it the reconstruction reads the LIVE nametable -- and at a frame
     * boundary the live nametable is the NEXT frame's map, because a game
     * writes its tiles in vblank. The background capture, by contrast, is this
     * frame's. So the two disagreed by 40% of the screen on any screen the game
     * was actively drawing, the gate failed, the compositor declined, and the
     * engine pillarboxed the picture: a 256-wide game with black bars, which
     * is exactly what a widescreen feature must never look like.
     *
     * A static screen agrees with itself, so the gate passed for two hundred
     * frames of the boot and failed on the town -- which is where the map is. */
    cyc_render_capture_frame_state(true);
    cyc_render_set_compositor(crys_ws_paint, NULL);
    crys_ws_sprites_set_enabled(1);
    s_ws_on = 1;
}

/* The reset callback. It runs BEFORE the activation plugins, so it undoes
 * whatever the last launch did and the plugin then sets it up again. */
static void crys_ws_disable(void)
{
    s_ws_on = 0;
    crys_ws_sprites_set_enabled(0);
    cyc_render_capture_background(false);
    cyc_render_capture_frame_state(false);
    cyc_render_set_compositor(NULL, NULL);
    cyc_video_request_width(256);
    crys_crop_apply(0, 0, 0, 0);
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

/* The host's own flags. Widescreen is a mod package
 * (crystalis.widescreen, activated in crys_ws_enable below), not a host
 * flag; there is deliberately no --widescreen switch here. */
static const CycHostOption CRYS_OPTIONS[] = {
    { "--record-input", true, "record the played session to FILE as a replayable --input vector" },
    { "--crop", true, "overscan crop as L:T:R:B pixels, \"game\" for this cartridge's, or \"off\"" },
    { "--crt", true, "present the picture through a CRT/composite filter (0/1; default follows the launcher)" },
    { "--upscaler", true, "scale the picture: epx, mmpx, xbr2, xbr3, or off (default follows the launcher)" },
    { "--upscaler-scale", true, "the upscaler's factor: 2, 3 or 4 (xBR honours it; EPX is 3x and MMPX 2x only)" },
    { "--ppu-overclock", true, "extra blank scanlines before NMI (0-262); 0 = stock timing" },
    { "--cheat", true, "arm a libretro cheat code now, e.g. --cheat 03C1:FF; repeat, or join several with ';'" },
    { "--cheats", true, "load a RetroArch .cht cheat file (supersedes any --cheat already given)" },
    { "--no-cheats", false, "drop every loaded cheat and restore stock RAM" },
    { "--demo-record", true, "record a demo capture to replays/<name>.crysdemo" },
    { "--demo-play", true, "replay a demo capture from a .crysdemo file" },
    { "--demo-list", false, "list available demo captures and exit" },
    { "--remove-sprite-limit", false, "draw every attempted sprite host-side, so characters are never truncated or dropped by the 8-per-scanline limit" },
    { "--diorama", true, "present the picture as a tilted-floor diorama scene (0/1; default follows the launcher)" },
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
    if (!strcmp(name, "--ppu-overclock")) {
        if (!value || !value[0]) {
            fprintf(stderr, "--ppu-overclock needs a value: 0..%d\n", CRYS_OC_MAX);
            return false;
        }
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end || v < 0 || v > CRYS_OC_MAX) {
            fprintf(stderr, "--ppu-overclock: value must be 0..%d\n", CRYS_OC_MAX);
            return false;
        }
        crys_oc_apply((int)v);
        return true;
    }
    {
        /* The diorama is a separate translation unit
         * (src/crys_diorama.c); -1 means "not ours". */
        int rc = crys_diorama_option(name, value);
        if (rc >= 0) return rc != 0;
    }
    {
        /* Sprite-limit removal is a separate translation unit
         * (src/crys_flicker.c); -1 means "not ours". */
        int rc = crys_flicker_option(name, value);
        if (rc >= 0) return rc != 0;
    }
    {
        /* The demo system is a separate translation unit; it runs before
         * the cheats so --demo-play sets up before anything else checks
         * state. -1 means "not ours". */
        int rc = crys_demo_option(name, value);
        if (rc >= 0) return rc != 0;
    }
    {
        /* Cheats are a separate translation unit (src/crys_cheats.c, the
         * one unit that writes guest RAM); -1 means "not ours". */
        int rc = crys_cheats_option(name, value);
        if (rc >= 0) return rc != 0;
    }
    {
        /* The picture filters are a separate translation unit
         * (src/crys_display.c); -1 means "not ours". They run after the
         * mods activate, so a command-line value beats the launcher's
         * saved selection. */
        int rc = crys_display_option(name, value);
        if (rc >= 0) return rc != 0;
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

/* ------------------------------------------------------------------ *
 * PPU overclocking (crystalis.ppu-overclock)
 * ------------------------------------------------------------------ *
 *
 * Extra blank scanlines before the NMI, so the guest gets more CPU time
 * per frame: the engine's cyc_set_extra_scanlines(), the same mechanism
 * as MesenCE's "additional scanlines before NMI". The added lines are
 * blank (rendering is off above scanline 239) and the APU clock is
 * paused across them, so the picture stays 256x240 and the effect is
 * purely extra CPU time per frame. MMC3 is a supported mapper at this
 * pin (the engine accepts mappers 1, 2 and 4), so no support patch is
 * needed here -- only patch 003, which keeps the controller ports
 * clocked while the audio clock is frozen (a pad poll inside the added
 * window would otherwise read one bit sixteen times).
 *
 * This deliberately changes console timing, so it is off by default and
 * is not hardware-accurate. Measured on crys_playthrough at 262 lines
 * (2026-12-10): cycles/frame doubles (29,780 -> ~59,560); the story
 * intro runs ~40 frames ahead by f1250 (delay loops complete sooner),
 * while gameplay frames are mostly picture-identical at the same frame
 * with small phase differences -- unlike the sister game there is no
 * NMI-spin work counter to gain ticks from, so the benefit is
 * segment-dependent. No spurious input: the title still leaves on the
 * scripted START (f2250 identical, f2500 identical).
 */
#define CRYS_OC_DEFAULT 262   /* one extra frame's worth: ~2x the budget */

static void crys_oc_apply(int lines)
{
    if (lines < 0) lines = 0;
    if (lines > CRYS_OC_MAX) lines = CRYS_OC_MAX;
    s_oc_lines = lines;
    if (!cyc_set_extra_scanlines((unsigned)lines))
        /* Not an error: the launcher enables features before the cart is
         * attached, so the mapper gate says no yet. power_on re-applies
         * once the cart exists; say what is actually true. */
        fprintf(stderr, "ppu-overclock: %d extra scanlines queued; the cart is not "
                        "attached yet, applying at power-on\n", lines);
    else
        fprintf(stderr, "ppu-overclock: %d extra scanlines before NMI%s\n", lines,
                lines ? "" : " (stock timing)");
}

/* Runs when the launcher or a saved selection enables the feature. */
static void crys_oc_enable(void)
{
    const char *t = getenv("CRYS_PPUSCAN");
    if (t && t[0]) { crys_oc_apply(atoi(t)); return; }   /* headless A/B */
    crys_oc_apply(nes_mod_get_option_int("crystalis.ppu-overclock",
                                         "ppu-overclock", "scanlines",
                                         CRYS_OC_DEFAULT));
}

/* Reset callbacks run before active plugins, so a disabled feature
 * reliably restores stock timing on every launch. */
static void crys_oc_disable(void)
{
    s_oc_lines = 0;
    cyc_set_extra_scanlines(0);
}

/* Non-const: menu_items / menu_item_count / menu_callbacks depend on the
 * cheat file, which is not read until the machine is powered on, and a
 * static initialiser cannot call a function. crys_power_on fills those
 * three (tentative definition here, real one at the bottom).
 *
 * recomp-ui derives its section list from the `section` string on each
 * item, so a "Cheats" section appears with no engine and no recomp-ui
 * change -- and a game that declares no items gets no section at all. */
static CycHostExtras CRYS_EXTRAS;

/* Forward declaration: the combined menu callbacks are defined later in
 * the file, but crys_power_on needs them here. */
static const RecompRuntimeUiCallbacks *crys_menu_callbacks(void);

/* Band-limit the post-mixer waveform before the console's output stage.
 *
 * In the window the declared default (CRYS_EXTRAS.audio_synthesis_default,
 * patches/002) seeds the same choice when config.ini carries no
 * [Audio] Synthesis key, and a saved key -- the player's menu choice --
 * wins over both. This request is what the headless host honours (it has
 * no settings loader), and CRYS_AUDIO_SYNTH=legacy|boxcar keeps a
 * same-binary A/B path for audio gates there. The legacy box average
 * decimates the 1.789 MHz mixer waveform without a low-pass, so mixer
 * edges above the output Nyquist fold back into the audible band; the
 * band-limited step synthesizer spreads each level change over a
 * windowed-sinc kernel instead. Pitch, channel clocks, the nonlinear
 * mixer and the console output stage are unchanged, and no guest state
 * moves: --hash-out is identical in both modes (measured at step 1). */
static void crys_power_on(void *ctx)
{
    (void)ctx;
    /* Re-apply the requested CPU-budget enhancement: cyc_power_on()
     * cleared the extra-timing state after the mod activated (see
     * crys_oc_apply). 0 is the stock default, so with the feature off
     * this changes nothing. */
    if (s_oc_lines) {
        if (cyc_set_extra_scanlines((unsigned)s_oc_lines))
            fprintf(stderr, "ppu-overclock: %d extra scanlines before NMI (applied)\n",
                    s_oc_lines);
        else
            fprintf(stderr, "ppu-overclock: still refused %d extra scanlines after "
                            "power-on; running at stock timing\n", s_oc_lines);
    }
    const char *t = getenv("CRYS_TRACE");
    crys_display_set_trace(t && t[0] == '1');
    crys_diorama_set_trace(t && t[0] == '1');
    const char *synth = getenv("CRYS_AUDIO_SYNTH");
    cyc_set_audio_synthesis(synth &&
                            (!strcmp(synth, "legacy") ||
                             !strcmp(synth, "boxcar"))
                                ? CYC_AUDIO_SYNTH_LEGACY
                                : CYC_AUDIO_SYNTH_BAND_LIMITED);
    /* Cheats: load the default .cht (beside the executable, named after
     * this ROM), re-arm substitutions against the image as mapped now,
     * and hand the rows to the menu. Nothing is armed until a row (or
     * --cheat) turns a code on. */
    crys_cheats_set_trace(t && t[0] == '1');
    crys_cheats_power_on();
    crys_demo_power_on();
    {
        /* The host copies menu_items once, so the combined array has to
         * outlive this function -- static storage. Cheats rows first,
         * then the demo system's Replays rows. */
        static RecompRuntimeUiItem s_all_items[256];
        static char s_all_keys[256][64];
        size_t cn = 0, dn = 0;
        const struct RecompRuntimeUiItem *ci = crys_cheats_menu_items(&cn);
        const struct RecompRuntimeUiItem *di = crys_demo_menu_items(&dn);
        size_t total = 0;
        for (size_t i = 0; i < cn && total < 256; i++) {
            s_all_items[total] = ci[i];
            snprintf(s_all_keys[total], sizeof s_all_keys[0], "%s",
                     ci[i].key ? ci[i].key : "");
            s_all_items[total].key = s_all_keys[total];
            total++;
        }
        for (size_t i = 0; i < dn && total < 256; i++) {
            s_all_items[total] = di[i];
            snprintf(s_all_keys[total], sizeof s_all_keys[0], "%s",
                     di[i].key ? di[i].key : "");
            s_all_items[total].key = s_all_keys[total];
            total++;
        }
        CRYS_EXTRAS.menu_items = s_all_items;
        CRYS_EXTRAS.menu_item_count = total;
        CRYS_EXTRAS.menu_callbacks = crys_menu_callbacks();
    }
}

/* ---- combined menu callbacks: dispatches by key prefix ----
 * The cheats unit owns its callbacks (step 5 adds the demo unit's here).
 * This wrapper picks the right one so the host sees a single callbacks
 * struct. */
static int crys_menu_get_value(void *ctx, const RecompRuntimeUiItem *item,
                               int *value_out)
{
    if (!item || !item->key) return 0;
    if (!strncmp(item->key, "crys.cheat.", 11)) {
        const struct RecompRuntimeUiCallbacks *cb = crys_cheats_menu_callbacks();
        return cb && cb->get_value ? cb->get_value(ctx, item, value_out) : 0;
    }
    return 0;
}

static int crys_menu_set_value(void *ctx, const RecompRuntimeUiItem *item,
                               int value)
{
    if (!item || !item->key) return 0;
    if (!strncmp(item->key, "crys.cheat.", 11)) {
        const struct RecompRuntimeUiCallbacks *cb = crys_cheats_menu_callbacks();
        return cb && cb->set_value ? cb->set_value(ctx, item, value) : 0;
    }
    return 0;
}

static int crys_menu_run_action(void *ctx, const RecompRuntimeUiItem *item)
{
    if (!item || !item->key) return 0;
    /* Prefix length derived from the literal (see crys_cheat_index):
     * "crys.demo." is 10 chars where the sister project's was 9. */
    if (!strncmp(item->key, "crys.demo.", sizeof("crys.demo.") - 1))
        return crys_demo_menu_run_action(ctx, item);
    return 0;
}

static int crys_menu_is_enabled(void *ctx, const RecompRuntimeUiItem *item)
{
    if (!item || !item->key) return 0;
    if (!strncmp(item->key, "crys.cheat.", 11)) {
        const struct RecompRuntimeUiCallbacks *cb = crys_cheats_menu_callbacks();
        return cb && cb->is_enabled ? cb->is_enabled(ctx, item) : 0;
    }
    if (!strncmp(item->key, "crys.demo.", sizeof("crys.demo.") - 1))
        return crys_demo_menu_is_enabled(ctx, item);
    return 0;
}

static const RecompRuntimeUiCallbacks *crys_menu_callbacks(void)
{
    static const RecompRuntimeUiCallbacks cb = {
        .get_value = crys_menu_get_value,
        .set_value = crys_menu_set_value,
        .run_action = crys_menu_run_action,
        .is_enabled = crys_menu_is_enabled,
    };
    return &cb;
}

/* The real definition (see the tentative one above crys_power_on). */
static CycHostExtras CRYS_EXTRAS = {
    .present = crys_present,
    .power_on = crys_power_on,
    .frame_begin = crys_frame_begin,
    .frame_end = crys_frame_end,
    .input = crys_input,
    .event = crys_diorama_event,
    .options = CRYS_OPTIONS,
    .option_count = sizeof CRYS_OPTIONS / sizeof CRYS_OPTIONS[0],
    .option = crys_option,
    .tcp_setup = crys_cheats_tcp_setup,
    .ui_is_open = crys_demo_ui_is_open,
    .ui_render = crys_demo_ui_render,
    /* This title's shipped sound is the band-limited synthesis: the
     * windowed host seeds it as the default when config.ini has no
     * [Audio] Synthesis key (patches/002); a saved key wins. */
    .audio_synthesis_default = CYC_AUDIO_SYNTH_BAND_LIMITED,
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
    nes_mod_register_reset_callback(crys_ws_disable);
    nes_mod_register_activation_plugin(CRYS_WS_PKG, crys_ws_enable);
    nes_mod_register_reset_callback(crys_display_disable_crt);
    nes_mod_register_activation_plugin("crystalis.crt", crys_display_enable_crt);
    nes_mod_register_reset_callback(crys_display_disable_scaler);
    nes_mod_register_activation_plugin("crystalis.upscaler", crys_display_enable_scaler);
    nes_mod_register_reset_callback(crys_oc_disable);
    nes_mod_register_activation_plugin("crystalis.ppu-overclock", crys_oc_enable);
    nes_mod_register_reset_callback(crys_flicker_disable);
    nes_mod_register_activation_plugin("crystalis.remove-sprite-limit", crys_flicker_enable);
    nes_mod_register_reset_callback(crys_diorama_disable);
    nes_mod_register_activation_plugin("crystalis.diorama", crys_diorama_enable);
    crys_ws_register_sprite_hooks();

}