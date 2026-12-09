/*
 * crys_recon.h - the playfield, rebuilt from the frame's own state.
 *
 * See crys_recon.c.  Research §19.4 and §20.9.
 */
#ifndef CRYS_RECON_H
#define CRYS_RECON_H

#include <stdint.h>

/* Rebuild the background into `out` (256x240 ARGB) from the frame's own
 * nametable, CHR and palette.
 *
 * `map_x0` and `map_y0` are the map PIXEL the picture's column 0 and row 0
 * sit at; the nametable is 32 tiles by 30 tiles, so both wrap.  They are
 * parameters because the engine's scroll accessors are not directly usable:
 * the horizontal one reports the nametable slot of the line's first VISIBLE
 * tile, and the vertical one is measured as three coarse rows wrong on the
 * playfield (research §4.11.1). */
void crys_recon_playfield(uint32_t *out, int width, int height,
                          int map_x0, int map_y0);

/* Render a ROW OF TILES from a tile list, into `out` (width x 8 ARGB).
 *
 * The game's own map expansion emits the map's row as 32 tile indices (16
 * two-tile shapes), and the margin needs that row as pixels.  This is the
 * renderer for it: it reads the LIVE CHR and palette, so it works inside an
 * isolated scope where the expansion's own CHR bank switch is in effect.
 *
 * `tiles` holds `ntiles` tile indices; `attr` holds the attribute byte for
 * each 4-column group (the PPU's attribute table is 8 groups of 4 tiles across,
 * and each byte's four quadrants are the two bits); `attr_row` is the map row
 * the attribute bytes belong to, which selects the quadrants; `pat_table` is 0
 * or 1 for the background pattern table.
 *
 * `out` is written at (0, 0) and is `width` by 8 pixels. */
void crys_recon_tilerow(uint32_t *out, int width,
                        const uint8_t *tiles, int ntiles,
                        const uint8_t *attr, int attr_row, int pat_table);

#endif /* CRYS_RECON_H */
