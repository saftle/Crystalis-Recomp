/*
 * crys_recon.c - the playfield, rebuilt from the frame's own state.
 *
 * The machine's picture is the ground truth.  This rebuilds the playfield from
 * the frame's OWN nametable, CHR and palette -- the state as the frame was
 * DRAWN, not the live state, which at a frame boundary is the next frame's --
 * and the two are compared pixel for pixel.
 *
 * WHY IT IS HERE.  The map is the game's own data, and the game streams it into
 * the nametable as the camera walks.  The pixels of the part of the map the
 * camera has not reached yet are therefore recoverable: put the chunk in the
 * nametable and render it.  This is the renderer that does it, and it is also
 * the thing that makes the margin's own map column's FULL HEIGHT available
 * rather than only the 24 rows the camera happens to be showing.
 *
 * THE ORIGIN IS A PARAMETER, because the engine's scroll accessors are not
 * directly usable: the horizontal one reports the nametable slot of the line's
 * FIRST VISIBLE tile (the PPU has already fetched the line's first two tiles at
 * dot 1), and the vertical one is measured as three coarse rows wrong on the
 * playfield (research §4.11.1, plan item 6b).  So the caller passes the map
 * pixel the picture's column 0 and row 0 sit at, and the renderer walks the
 * nametable from there.
 *
 * Research §19.4 measured this routine at 188 of 61,440 pixels (0.31%) against
 * the machine's own background capture.  §20.9 is the record.
 */
#include "crys_recon.h"
#include "cyc_render.h"

#include <string.h>

/* Is this line the map's, and not the status bar's?
 *
 * The game splits the scroll mid-frame (the MMC3 IRQ handler rewrites $2006
 * for the HUD), so a screen is a stack of bands, and the bottom one is the
 * status bar.  The horizontal accessor is sound (research §20.9), and the HUD
 * is pinned at world x 0, so the map's lines are the ones at the camera's
 * scroll. */
static int crys_recon_is_map_line(int y)
{
    if (y < 0 || y > 239) return 0;
    return cyc_render_line_scroll_x(y) == cyc_render_line_scroll_x(0);
}

/* The attribute byte for a tile.
 *
 * The PPU's attribute table is 64 bytes: 8 groups of 8 tiles across and 8
 * down, each group covering 16 pixels, so the group is (row>>2, col>>2) and the
 * four quadrants are the two bits.
 *
 * AND IT IS AT $23C0, NOT $2400.  The attribute table is the last 64 bytes of
 * the 1 KB nametable page, and **on this cartridge $2400 is the SAME PAGE as
 * $2000** (§4.6: the two horizontal pages alias, because the mirroring drops
 * the page bit).  Reading the attributes from $2400 therefore reads the
 * nametable's first bytes, and every tile is given the wrong palette. */
static uint8_t recon_attr(int row, int col)
{
    uint8_t a = cyc_render_frame_nametable((uint16_t)(0x23C0 + (row >> 2) * 8 + (col >> 2)));
    int shift = ((row & 2) << 1) | (col & 2);
    return (uint8_t)((a >> shift) & 3);
}

/* One pixel of the background, at the tile and the pixel within it. */
static uint32_t recon_pixel(int nt_row, int tile_col, int pat_table,
                            int row_in_tile, int fine_x)
{
    uint8_t tile = cyc_render_frame_nametable((uint16_t)(0x2000 + nt_row * 32 + tile_col));
    uint16_t chr = (uint16_t)((pat_table << 12) | (tile * 16) + row_in_tile);
    uint8_t lo = cyc_render_frame_chr(chr);
    uint8_t hi = cyc_render_frame_chr((uint16_t)(chr + 8));
    int bit = 7 - fine_x;
    int v = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
    if (v == 0) return cyc_render_frame_color(0);
    uint8_t attr = recon_attr(nt_row, tile_col);
    return cyc_render_frame_color((attr * 4) + v);
}

/* A ROW OF TILES, rendered from a tile list.
 *
 * The tile list is what the game's own map expansion leaves in the $6000
 * window: the map's row as 32 tile indices, 16 two-tile shapes.  The CHR and
 * the palette are read LIVE, so this runs inside an isolated scope where the
 * expansion's own CHR bank switch is in effect (research 22.13).
 *
 * The attributes are the PPU's own: the attribute table is 8 bytes per map
 * row, one per 4-column group, and each byte's four quadrants are the two
 * bits -- the same convention recon_attr() reads, but from a byte the caller
 * supplies rather than from the frame's captured table. */
void crys_recon_tilerow(uint32_t *out, int width,
                        const uint8_t *tiles, int ntiles,
                        const uint8_t *attr, int attr_row, int pat_table)
{
    for (int col = 0; col < ntiles && col * 8 < width; col++) {
        uint8_t tile = tiles[col];
        int a = attr[col >> 2];
        int shift = ((attr_row & 2) << 1) | (col & 2);
        uint8_t pal = (uint8_t)((a >> shift) & 3);
        for (int ry = 0; ry < 8; ry++) {
            uint16_t chr = (uint16_t)((pat_table << 12) | (tile * 16) + ry);
            uint8_t lo = cyc_render_chr(chr);
            uint8_t hi = cyc_render_chr((uint16_t)(chr + 8));
            for (int fx = 0; fx < 8; fx++) {
                int x = col * 8 + fx;
                if (x >= width) break;
                int bit = 7 - fx;
                int v = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
                out[(size_t)ry * width + x] =
                    v ? cyc_render_palette(pal * 4 + v) : cyc_render_palette(0);
            }
        }
    }
}

/* THE PLAYFIELD, rebuilt.
 *
 * `out` is 256x240 ARGB.  `map_x0` and `map_y0` are the map PIXEL the
 * picture's column 0 and row 0 sit at: the nametable is 32 tiles by 30 tiles,
 * so both wrap.
 */
void crys_recon_playfield(uint32_t *out, int width, int height,
                          int map_x0, int map_y0)
{
    int per_line = (map_x0 == 0 && map_y0 == 0);
    /* THE TWO ORIGINS, AND THE CONSTANT BETWEEN THEM.
     *
     * The accessor's scroll is the GAME's scroll, and the count is the
     * CAMERA's position, and they differ by a constant that changes at each
     * screen change -- MEASURED: the count and the accessor agree on the map's
     * row origin on only 693 of 3,200 frames, and the constant takes the
     * values 236, 192, 200, 8 and 3.
     *
     * The strip is indexed by the COUNT, so the renderer's rows have to be
     * shifted by that constant or the margin gets the map's rows at the wrong
     * height -- which looks like coloured stripes, and is exactly the "real
     * pixels in the wrong place" this feature must never show. */
    int d = 0;
    if (!per_line)
        d = (map_y0 - (cyc_render_line_scroll_y(0) & 511)) & 511;
    memset(out, 0, (size_t)width * height * sizeof(uint32_t));
    for (int y = 0; y < height && y < 240; y++) {
        int pat_table = (cyc_render_line_bg_table(y) & 0x1000) ? 1 : 0;
        /* THE VERTICAL IS THE COUNTED POSITION, not the accessor's scroll.
         *
         * MEASURED: the count and the accessor agree on the map's row origin
         * on only 693 of 3,200 frames, and they differ by a constant that
         * changes at each screen change (236, 192, 200, 8, 3) -- because the
         * count is the CAMERA's position and the accessor's scroll is the
         * GAME's scroll, and the map's origin in the vertical is the thing
         * §20.7 says is not tracked.  The camera's position is what the map's
         * rows are indexed by.
         *
         * And the accessor's vertical is separately wrong below the game's
         * mid-frame scroll split (§4.11.1's "+3 coarse rows"), and it is the
         * STATUS BAR's scroll there, not the map's.
         *
         * The HORIZONTAL is the accessor's, per line, because it is sound
         * (§20.9) and it names the nametable's column directly. */
        int my;
        if (!per_line) {
            my = map_y0 + y;
        } else if (y < 192) {
            my = (cyc_render_line_scroll_y(y) + d) & 511;
        } else {
            /* THE MAP CONTINUES DOWNWARD PAST THE PLAYFIELD.  Below the split
             * the accessor's scroll is the STATUS BAR's, not the map's -- the
             * MMC3 IRQ handler rewrote $2006 for the HUD -- so the map's rows
             * there are the ones the map would have had if the picture had
             * gone on.  Which is what the margin needs: the map's FULL height
             * for the columns the camera is over, not the 24 rows it shows.
             *
             * THE LAST MAP LINE, and not line 191: on a town frame the HUD
             * starts at line 191, so continuing from there continued the HUD's
             * scroll, and the margin showed 48 rows of the wrong map. */
            static int last_map = 191;
            if (last_map >= 192) last_map = 191;
            while (last_map > 0 && !crys_recon_is_map_line(last_map)) last_map--;
            my = (cyc_render_line_scroll_y(last_map) + d + (y - last_map)) % 240;
        }
        int nt_row = (my >> 3) % 30;
        int row_in_tile = my & 7;
        for (int x = 0; x < width && x < 256; x++) {
            int mx = per_line ? cyc_render_line_scroll_x(y) + x : map_x0 + x;
            int tile_col = (mx >> 3) % 32;
            int fine_x = mx & 7;
            out[(size_t)y * width + x] = recon_pixel(nt_row, tile_col, pat_table,
                                                    row_in_tile, fine_x);
        }
    }
}
