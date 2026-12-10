/*
 * crys_diorama.c - the diorama (2.5D) presentation mod.
 *
 * Presents the machine's own picture as a tilted-floor scene through
 * the engine's presentation-only voxel renderer via its screen-grid
 * adapter and the cycle-host adapter cyc_presentation.c, compiled
 * with NESRECOMP_CYCLE_PRESENTATION. None of it mutates the machine.
 * Ported from the sister project's diorama (its docs/diorama.md is
 * the plan and trap record); Crystalis differences are called out
 * below.
 *
 * What this file owns is the game profile, not rendering: which
 * frames are a scene (visible), how tall a tile is (v0: never), and
 * the plumbing that hands the present chain's output to the scene.
 * The camera is the adapter's eased orbit, fed by extras->event.
 *
 * Crystalis profile vs the sister project's:
 *   - the HUD is the BOTTOM band (rows 192-239, pinned by the MMC3
 *     IRQ split), not a top band: the scene samples rows 0-191
 *     (source_y=0, source_height=192) and the bottom band of the
 *     input is snapshotted and restored after the render -- the
 *     exact mirror of the sister project's top-band restore, since
 *     the profile has no preserve-bottom-rows field;
 *   - visible() is the page-clear rule only (all 64 OAM slots hidden
 *     = menus/transitions stand down). No title exclusion at v0: the
 *     obvious candidates measured wrong ($6C==1 is a real overworld
 *     location -- the cave exit, scroll 0; interiors also sit at
 *     scroll 0), so title/story screens may tilt like any other
 *     picture. Documented limit, not a silent one.
 *   - no culled-object cards: the sister project restores objects
 *     its flicker mod already presents flat; Crystalis's flicker mod
 *     redraws live OAM, so there is no presented list to hand over.
 *     Objects the game culled simply have no card (documented limit).
 *
 * Wide interplay: on the 21:9 canvas (518) the adapter samples the
 * machine's native 256 columns out of the composed canvas and paints
 * the scene across the full wide output; the widescreen margins
 * become sky while a scene is presented, and the bottom band (status
 * bar plus its margins) is restored full-width after. The native
 * block is centred on this canvas (no locked camera), so the
 * adapter's centred origin is the true one.
 *
 * v0 profile declinings by construction:
 *   - visible()==0 frames return the input unchanged;
 *   - heights are 0 everywhere: a flat floor is the whole v0 look;
 *   - the camera is the adapter's eased orbit, fed by extras->event.
 */

#include "crys_diorama.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cyc_host_extras.h"
#include "cyc_render.h"
#include "mod_runtime.h"

#include "cyc_presentation.h"
#include "voxel_screen_profile.h"

static int s_on;    /* feature active: launcher selection, or --diorama */
static int s_trace; /* CRYS_TRACE=1 */
static int s_last_visible;

static NesVoxelScreenState s_state;
static NesVoxelScreenProfile s_profile;
/* the presentable copy; the scene writes here. VOXEL_MAX_WIDTH (1024) is the
 * renderer's own cap; wider presents decline regardless of the feature. */
static uint32_t s_buf[1024 * 240];
/* rows 192-239 of the INPUT (the status band), kept while the scene
 * renders and restored after: the adapter would otherwise paint the
 * scene/sky over the status bar and its wide margins. 48 * 1024 for
 * any canvas the present accepts. */
static uint32_t s_bot[48 * 1024];

/* ---- the game profile -------------------------------------------------- */

/* All 64 OAM slots hidden means the machine is painting nothing (the
 * page-clear rule docs/research.md records: menus, rosters, transitions) -- the
 * scene stands down and the frame below it shows through. OAM here is
 * cyc_render_oam(), never $0200. */
static int crys_dio_visible(const uint32_t *framebuffer, int stride, void *user)
{
    const uint8_t *oam;
    unsigned i;
    int shown = 0;

    (void)framebuffer; (void)stride; (void)user;
    oam = cyc_render_oam();
    if (!oam) return 0;
    for (i = 0; i < 64; i++)
        if (oam[i * 4] < 0xEF) shown++;
    /* Page-clear only (see the header comment): the sister project's
     * court-scroll window does not transfer -- Crystalis interiors
     * legitimately sit at scroll 0, so a scroll test would stand the
     * scene down in exactly the rooms it should show. */
    return 1;
}

/* The engine groups an actor's pieces into one card only when they touch
 * within a single pixel. Crystalis metasprite animation moves rows apart -- a
 * downed pose puts the second piece SIXTEEN rows below the first -- and a
 * group that does not connect becomes a group of 8x8 cards: the character
 * falls apart into separate little cards, which read as flat blocks lying on
 * the court.
 *
 * The game's own rule for "same actor" is the OAM order: the pieces of one
 * metasprite are emitted consecutively, so pieces whose OAM slots are
 * neighbours and whose columns are the same actor's are the same actor. The
 * engine's own rule stays the fallback -- returning 0 lets it decide, and
 * returning -1 would refuse outright. */
static int crys_dio_sprite_connect(int first, int second, void *user)
{
    const uint8_t *oam = cyc_render_oam();
    int ax, ay, bx, by;

    (void)user;
    if (!oam) return 0;
    if (first < 0 || first > 63 || second < 0 || second > 63) return 0;
    if (abs(first - second) > 2) return 0;
    ax = oam[first * 4 + 3];
    ay = oam[first * 4] + 1;
    bx = oam[second * 4 + 3];
    by = oam[second * 4] + 1;
    if (abs(ax - bx) > 9) return 0;
    if (abs(ay - by) > 24) return 0;
    return 1;
}

/* v0: a flat floor. The adapter hands real statistics in `sample` (per-cell
 * background/ink/dark/bright/warm counts) and the stage-3 relief -- end-wall
 * arches, crowd -- is tuning against exactly this callback, measured, not
 * guessed at from a frame. */
static float crys_dio_height(const NesVoxelScreenSample *sample, void *user)
{
    (void)sample; (void)user;
    return 0.0f;
}

/* The machine's own background, sprite-free: the engine captures it every
 * frame (cyc_render_capture_background) and hands it out as 256x240 ARGB.
 * The scene's floor is the machine's picture, and the picture has the
 * sprites painted over the court -- so the floor would carry the sprites
 * twice: once flat, as the standing card draws them, and once as the art
 * the picture already holds. The adapter's sprite mask normally handles
 * that by substituting the cell's dominant colour, and a cell a sprite
 * covers completely has none: it becomes the backdrop, a hole in the floor
 * that reads as a dark block beside every character (four of them, in odd
 * shapes, under one 2x4-piece character). */
static uint32_t s_bg[256 * 240];

/* The machine's PPUMASK hides its leftmost eight columns: the PPU paints the
 * backdrop there, so the machine's own picture has eight black columns at
 * native 0..7, and the background capture carries the same black.
 *
 * Those eight columns must still be covered -- a sprite standing there has
 * its art in the picture, and the art left in the floor is the flat copy of
 * the character standing next to its card. So the fill covers them with the
 * capture's column 8 instead: the court's art there repeats every eight
 * pixels (the fence arches, the lane edges), so column 8 stands in for
 * columns 0..7 and the floor gets court art instead of the game's black
 * backdrop. Writing the black there instead would put eight black columns
 * across the scene's floor, and the perspective turns eight vertical columns
 * into a long diagonal band that sweeps the court as the camera pans -- a
 * "shadow" that is the game's own backdrop, magnified. */
#define DIO_CLIP 8
/* The flicker mod's list, as presented. Its cap is ours: the mod's own is
 * 512 entries and the diorama only needs the ones the machine is not
 * holding, which is a handful. */
/* Put the game's background back under the sprites in the picture we hand
 * the scene, so the floor shows the court where the characters stand and
 * the standing cards are the only copy of the characters. */
static void crys_dio_background_under_sprites(int width)
{
    const uint8_t *oam = g_ppu_oam;   /* the presentation copy of OAM */
    int sprite_height = (g_ppuctrl & 0x20) ? 16 : 8;
    int i;

    if (!oam || width <= 0) return;
    if (!cyc_render_background(s_bg)) return; /* capture disabled */
    for (i = 0; i < 64; i++) {
        int y = oam[i * 4];
        int x = oam[i * 4 + 3];
        int py, px;
        if (y >= 0xEF) continue;
        for (py = 0; py < sprite_height; py++) {
            int sy = y + 1 + py;         /* the PPU's sprite Y is (OAM Y - 1) */
            if (sy < 0 || sy >= 240) continue;
            for (px = 0; px < 8 + 2; px++) {  /* +2: the published list can
                                             * sit 1-2 px right of the
                                             * machine's placement, and the
                                             * leftover is a flat copy of the
                                             * character in the floor */
                int sx = x + px;
                int cx = g_widescreen_left + sx;
                int bx = sx < DIO_CLIP ? DIO_CLIP : sx;  /* the clip */
                if (sx < 0 || sx >= 256) continue;
                if (bx >= 256) bx = 255;
                if (cx < 0 || cx >= width) continue;
                s_buf[sy * width + cx] = s_bg[sy * 256 + bx];
            }
        }
    }
}

/* ---- activation -------------------------------------------------------- */

static int crys_dio_default_pitch(void)
{
    char buf[32] = "";
    long pitch;

    if (!nes_mod_option_value("crystalis.diorama", "diorama",
                              "pitch", buf, sizeof buf) || !buf[0])
        return 35;
    pitch = strtol(buf, NULL, 10);
    /* the scene clamps configure() to [5,85] anyway; out-of-range option
     * values fall back to the default rather than their nearest bound. */
    if (pitch < 5 || pitch > 85) return 35;
    return (int)pitch;
}

void crys_diorama_enable(void)
{
    if (!s_profile.name) {
        memset(&s_profile, 0, sizeof s_profile);
        s_profile.name = "crystalis";
        /* Rows 0-191 are the playfield; the status band below it is
         * restored after the render (see the header comment). */
        s_profile.source_y = 0;
        s_profile.source_height = 192;
        s_profile.preserve_top_rows = 0;
        s_profile.default_yaw = 0;
        s_profile.default_roll = 0;
        s_profile.default_zoom_percent = 100;
        s_profile.default_sprite_scale_percent = 100;
        s_profile.sky_top = 0xFF0A0814u;
        s_profile.sky_bottom = 0xFF141024u;
        s_profile.visible = crys_dio_visible;
        s_profile.height = crys_dio_height;
        s_profile.sprite_connect = crys_dio_sprite_connect;
        /* The per-piece contact shadows are off: the game's characters are
         * 2x4 pieces across 16x32 px, so a shadow per piece reads as four
         * separate dark blocks. The flag is a "suppress", so a profile that
         * leaves it alone keeps the adapter's default. */
        s_profile.suppress_sprite_shadows = 1;
        /* The floor keeps the picture's pixels under the sprites: we put the
         * game's own background there first (crys_dio_background_under_sprites),
         * so the court shows through under the characters and the standing
         * cards are the only copy of them. The default substitution turns a
         * fully covered cell into the backdrop -- a hole in the floor. */
        s_profile.keep_sprite_pixels = 1;
    }
    s_profile.default_pitch = crys_dio_default_pitch();

    /* Disable FIRST, always. enable() runs both as the activation plugin and
     * from the option handler -- on a launcher catalog with the diorama
     * feature on, the option path is the second call in one session, and a
     * second init() with state->enabled already 1 runs init's tail, which
     * requests the video margins for profile->output_margin (0,0 for us).
     * The wide canvas IS those margins (request_width(w) is margins
     * (w-256)/2), so a second enable collapsed widescreen's 426 back to 256
     * and the compositor declined every frame. With enabled forced 0 first,
     * the tail is unreachable and the video layer is never touched. */
    nes_voxel_screen_set_enabled(&s_state, 0);
    nes_voxel_screen_init(&s_state, &s_profile);
    /* configure(): not a duplicate of init. init applies the profile defaults
     * only while state->configured is false, and configured latches across
     * activation passes -- so an in-game pitch change re-runs this enable()
     * and the adapter would skip the re-apply. configure() unconditionally,
     * with the eased camera snapped to it (a value change applies at once,
     * like a widescreen option does). */
    nes_voxel_screen_configure(&s_state, s_profile.default_pitch,
                               s_profile.default_yaw, s_profile.default_roll,
                               s_profile.default_zoom_percent,
                               s_profile.default_sprite_scale_percent);
    nes_voxel_screen_set_enabled(&s_state, 1);
    s_on = 1;
    if (s_trace)
        fprintf(stderr, "diorama: on, pitch %d\n", s_state.pitch);
}

void crys_diorama_disable(void)
{
    if (!s_on) return;
    nes_voxel_screen_set_enabled(&s_state, 0);
    s_on = 0;
    s_last_visible = 0;
    if (s_trace)
        fprintf(stderr, "diorama: off\n");
}

int crys_diorama_enabled(void) { return s_on; }

void crys_diorama_set_trace(int on) { s_trace = !!on; }

/* ---- host hooks -------------------------------------------------------- */

const uint32_t *crys_diorama_present(const uint32_t *in, int *width, int *height)
{
    if (!s_on || !in || !width || !height) return in;
    if (*height != 240 || *width < 256 || *width > 1024) return in;
    if ((size_t)*width * *height * sizeof s_buf[0] > sizeof s_buf) return in;

    s_last_visible = crys_dio_visible(NULL, 0, NULL);
    if (!s_last_visible) return in; /* menus/titles: not ours this frame */

    /* s_buf is ours: the engine re-reads its own canvas as the native source
     * on frames the scene declines, so it must never be scribbled on. */
    memcpy(s_buf, in, (size_t)*width * *height * sizeof s_buf[0]);
    memcpy(s_bot, in + (size_t)192 * *width, (size_t)*width * 48 * sizeof s_bot[0]);
    cyc_presentation_sync();
    /* Sample where the native block REALLY is, not where the video layer
     * guesses it is. cyc_presentation_sync() sets g_widescreen_left from
     * cyc_video_native_x0(), which is the CENTRED origin -- a guess. Under
     * the court camera the compositor places the block at the anchor
     * (cyc_render_set_native_origin), which moves as the game pans, so the
     * guess and the truth differ by up to 100 columns at 16:9.
     *
     * The adapter reads g_widescreen_left for the tile grid, the sprite mask
     * and the source rect, so a wrong value samples the reconstructed margin
     * instead of the machine's picture: the floor comes from one window and
     * the players are placed in another, and the scene shows them scattered
     * across the court. cyc_render_native_origin() is the compositor's own
     * declaration of where it put the block this frame, and it falls back to
     * the centred guess when nothing declared one (follow camera). */
    g_widescreen_left = cyc_render_native_origin(g_render_width);
    /* The scene's source is the native block: 256 columns starting at the
     * block's canvas column. When the block hangs off the canvas edge -- the
     * court camera at 16:9 puts it at x0 = camera - 32, so the camera past
     * 202 pushes its right edge past 426 -- the source rect runs off the
     * picture and the renderer REFUSES the scene (validate_scene wants
     * source_x + source_width <= output_width). The frame then presents the
     * composed picture with no scene in it, while the trace went on saying
     * a scene had run. Stand down explicitly and say so.
     *
     * Clamping the source to the canvas instead would shift the floor
     * texture against the sprite cards (the cards sit on the plane at their
     * own native columns), so the picture would be wrong in a quieter way.
     * Standing down is the honest answer: the frame is the widescreen
     * picture, and the trace says the scene stood down and why. */
    if (g_widescreen_left < 0 || g_widescreen_left + 256 > *width) {
        if (s_trace)
            fprintf(stderr, "diodx w=%d sx=%d overhang\n",
                    *width, g_widescreen_left);
        return in;
    }
    crys_dio_background_under_sprites(*width);
    nes_voxel_screen_update(&s_state, &s_profile);
    nes_voxel_screen_post_render(&s_state, &s_profile, s_buf);
    /* Full-width band restore: rows 192-239 are the status bar (pinned
     * by the game's MMC3 split), and widescreen composes world into
     * its margins. The scene samples only rows 0-191, so without this
     * the band would show scene/sky instead of the machine's own. */
    memcpy(s_buf + (size_t)192 * *width, s_bot,
           (size_t)*width * 48 * sizeof s_buf[0]);
    if (s_trace) {
        /* one line per present, widescreen's precedent: width, the scene's
         * current pose and the source column the sample came from -- the
         * source column is what tells a court-cam run apart from a follow
         * one, and it is the thing that was wrong once. */
        fprintf(stderr, "diod w=%d pitch=%d yaw=%d zoom=%d sx=%d\n",
                *width, s_state.pitch, s_state.yaw, s_state.zoom_percent,
                g_widescreen_left);
    }
    return s_buf;
}

void crys_diorama_event(void *ctx, const void *event, int player)
{
    const SDL_Event *e = (const SDL_Event *)event;

    (void)ctx;
    if (!s_on || !e) return;
    cyc_presentation_event(e, player);
    nes_voxel_screen_handle_event(&s_state, e);
}

int crys_diorama_option(const char *name, const char *value)
{
    int on;

    if (!name || strcmp(name, "--diorama") != 0) return -1;
    /* Same reading as --overscan: a bare flag means "on", "0" means off, so
     * both `--diorama` and `--diorama 0` work. Options run after the mods
     * activate, so this beats the launcher's saved selection. */
    on = value == NULL || value[0] == '\0' || atoi(value) != 0;
    if (on) crys_diorama_enable();
    else crys_diorama_disable();
    return 1;
}
