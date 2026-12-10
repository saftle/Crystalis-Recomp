/*
 * crys_flicker.c - draw every OAM sprite, with no scanline limit.
 * See crys_flicker.h for the measured scope: hardware-limit drops
 * fixed, guest cursor-wrap truncation (parts never emitted) not.
 */
#include "crys_flicker.h"

#include "cyc_core.h"
#include "cyc_mod.h"
#include "cyc_render.h"
#include "cyc_video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_on;
static int s_presented_last;
static long s_stamps;

void crys_flicker_enable(void)
{
    /* The redraw reads the sprite-free background every presented
     * frame. Turning capture on here is shared state with widescreen
     * (which also enables it), so disable deliberately does NOT turn
     * it back off -- that would break widescreen's gate. */
    cyc_render_capture_background(true);
    s_on = 1;
    fprintf(stderr, "flicker: sprite limit removed -- every OAM sprite "
                    "is drawn, no 8-per-scanline limit\n");
}

void crys_flicker_disable(void)
{
    s_on = 0;
}

/* One OAM sprite onto a canvas at native origin xoff (0 at stock
 * width). Mirrors the engine's own sprite blit row for row
 * (8x8/8x16, per-line pattern table, flips, behind-background
 * priority, left-column clip). When skip_left8 is set (wide canvas),
 * native columns 0..7 are never touched: the widescreen stripe owns
 * them. Only sprite pixels are written -- never background -- so on a
 * wide canvas the compositor's decode-painted edge columns (the
 * redraw-edges fix for streamer-late tiles) survive underneath. */
static void crys_flicker_blit_oam(const uint8_t *s, uint32_t *out, int width,
                                  int xoff, int skip_left8)
{
    int top = s[0] + 1;
    if (s[0] >= 0xEF || top >= 240) return;   /* hidden slot */
    unsigned attr = s[2];
    int line = top < 240 ? top : 239;
    if (!(cyc_render_line_mask(line) & 0x10)) return;   /* sprites off */
    int tall = cyc_render_line_sprite16(line) ? 1 : 0;
    int rows = tall ? 16 : 8;
    uint16_t table = cyc_render_line_sprite_table(line);
    const uint8_t *opq = (attr & 0x20) ? cyc_frame_bg_opaque() : NULL;
    for (int r = 0; r < rows; r++) {
        int py = top + r;
        if (py < 0 || py >= 240) continue;
        if (!(cyc_render_line_mask(py) & 0x10)) continue;
        int trow = (attr & 0x80) ? (rows - 1 - r) : r;
        uint16_t base;
        if (tall) {
            base = (uint16_t)(((s[1] & 1) << 12) | ((s[1] & 0xFE) << 4));
            if (trow >= 8) { base = (uint16_t)(base + 16); trow -= 8; }
        } else {
            base = (uint16_t)(table | (s[1] << 4));
        }
        uint8_t lo = cyc_render_chr((uint16_t)(base + trow));
        uint8_t hi = cyc_render_chr((uint16_t)(base + trow + 8));
        for (int c = 0; c < 8; c++) {
            int px = s[3] + c;
            if (px < 0 || px >= 256) continue;
            if (skip_left8 && px < 8) continue;
            if (px < 8 && !(cyc_render_line_mask(py) & 0x04)) continue;
            int fx = (attr & 0x40) ? c : 7 - c;
            int v = ((lo >> fx) & 1) | (((hi >> fx) & 1) << 1);
            if (!v) continue;
            if (opq && opq[(size_t)py * 256 + px]) continue;
            int cx = xoff + px;
            if (cx < 0 || cx >= width) continue;
            out[(size_t)py * width + cx] =
                cyc_render_color(16 + (attr & 3) * 4 + v);
        }
    }
}

static uint32_t s_pic[256 * 240];
static uint32_t s_canvas[CYC_VIDEO_MAX_WIDTH * 240];

const uint32_t *crys_flicker_stamp(const uint32_t *src, int w, int h)
{
    if (!s_on || !src || w <= 0 || h <= 0) return src;
    const uint8_t *oam = cyc_render_oam();
    if (!oam) return src;
    if (!cyc_render_background(s_pic)) return src;   /* no capture yet */

    /* OAM slot order is priority order (slot 0 frontmost), so paint
     * back to front -- every slot, with no 8-per-scanline cut. */
    int presented = 0;
    for (int i = 63; i >= 0; i--)
        if (oam[i * 4] < 0xEF) presented++;
    s_presented_last = presented;
    s_stamps++;

    if (w == 256) {
        for (int i = 63; i >= 0; i--)
            crys_flicker_blit_oam(oam + i * 4, s_pic, 256, 0, 0);
        return s_pic;
    }

    /* Wide: blit the sprites onto our own copy of the compositor's
     * canvas, at the native block's origin. Only sprite pixels are
     * written, and native columns 0..7 are skipped entirely -- so the
     * widescreen decode (margins, stripe, and the redraw-edges paint
     * over streamer-late edge columns) survives underneath, and
     * margin-sprite paint in native columns is never erased. Measured
     * failure of the whole-block stamp this replaces: it overwrote
     * the decode-painted edge bands with the background capture's
     * streamer-late tiles, reintroducing the edge flicker the
     * widescreen feature's redraw-edges option exists to fix. */
    if (w > CYC_VIDEO_MAX_WIDTH || h > 240) return src;
    memcpy(s_canvas, src, (size_t)w * (size_t)h * sizeof(uint32_t));
    int x0 = cyc_render_native_origin(w);
    if (x0 < 0) x0 = (w - 256) / 2;
    if (x0 < 0 || x0 + 256 > w) return s_canvas;
    for (int i = 63; i >= 0; i--)
        crys_flicker_blit_oam(oam + i * 4, s_canvas, w, x0, 1);
    return s_canvas;
}

int crys_flicker_option(const char *name, const char *value)
{
    if (!name || strcmp(name, "--remove-sprite-limit")) return -1;
    int on = value == NULL || value[0] == '\0' || atoi(value) != 0;
    if (on) crys_flicker_enable();
    else crys_flicker_disable();
    return 1;
}

void crys_flicker_report(void)
{
    const char *t = getenv("CRYS_TRACE");
    if (!t || t[0] != '1') return;
    if (s_on || s_stamps)
        fprintf(stderr, "flicker: %ld redrawn frames, %d OAM sprites on "
                        "the last one\n", s_stamps, s_presented_last);
}
