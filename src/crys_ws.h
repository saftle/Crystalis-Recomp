/*
 * crys_ws.h - the widescreen feature's interface.
 *
 * See crys_ws.c for the whole story: the game is a window onto a location
 * (a grid of 256x240 screens), and a wide canvas is the same picture with
 * more of that location beside the character. The location is decoded
 * host-side from ROM at absolute camera coordinates (docs/research.md
 * section 23); outside the location rectangle is backdrop.
 */
#ifndef CRYS_WS_H
#define CRYS_WS_H

#include <stdbool.h>
#include <stdint.h>

/* Learn the world from the game's own picture: the map is wider than the screen
 * and the game writes the map's columns into the nametable as the camera
 * moves, so what it draws IS the world. */
void crys_ws_learn(void);
void crys_ws_world_reset(void);

/* Paint the margins over the canvas.
 *
 * The native columns are the machine's own picture, which the CALLER copies
 * over the canvas afterwards, so this does not touch them: it fills only the
 * columns outside them, from the decoded location, and leaves backdrop
 * outside the location rectangle.
 *
 * The return value is NOT a pixel count and NOT the engine's "I painted it"
 * flag -- the caller owns that. It is always 0. The disagreement count between
 * the strip and the machine's own picture is crys_ws_gate_diff() below, and
 * that is the number a diagnostic wants. */
int crys_ws_compositor(uint32_t *out, int width, int height, int native_x0,
                       int include_native);

/* The rows the gate judges: the playfield. The status bar below is drawn from a
 * different nametable page than the accessor reports for it (research section
 * 4.11.1) and is not part of the playfield the wide canvas extends. */
extern int crys_ws_map_rows;

/* The seam gate's verdict for the frame just finished, and the gate itself.
 * It must run where the background capture exists -- at the frame's end -- and
 * the compositor reads the verdict later. */
extern int crys_ws_gate_ok;
int crys_ws_gate(void);

/* How many playfield cells of the decoded location disagree with the
 * machine's own nametable tiles/attributes, and how many were compared.
 *
 * THIS IS THE ONE COMPARISON IN THE FEATURE, and it is the check that the
 * decode is right: the decoded location at the displayed scroll must equal
 * the machine's own tiles wherever the machine has streamed them. A
 * disagreement beyond streamer-lag transients means the decode is wrong,
 * and the gate refuses the margin rather than showing the wrong pixels. */
int crys_ws_gate_diff(int *seen);

/* The location's extent: its width in pixels, and how much of it lies west
 * of the view and east of it. */
int crys_ws_world_fill(int *left, int *right, int *total);

/* Cumulative gate disagreements (decoded cells the machine's streamer had
 * not written yet). A diagnostic quantity, not a verdict. */
extern long crys_ws_conflicts;

/* Track the camera and report whether the current screen is pannable. A jump
 * (a screen change) resets it; a drift (the camera following the player) sets it.
 * Only a pannable screen is worth widening. */
int crys_ws_track_camera(int sx);
int crys_ws_pannable(void);

/* The displayed scroll position, for diagnostics. */
void crys_ws_position(long *x, long *y);

/* Whether the compositor also paints the native picture's entering-edge
 * art columns (leftmost/rightmost 8px) from the decode instead of leaving
 * the machine's pixels there. Set from the widescreen feature's
 * redraw_edges option (default on). */
void crys_ws_set_redraw_edges(int on);

/* Per-edge transient flags from the last gate comparison: side 0 = left
 * edge (native cols 8..23), side 1 = right (240..255). Set only on
 * frames where the decoded tiles/attributes disagree with the machine's
 * NT at that edge (the streamer/attr staging a frame late). The
 * compositor and the paint copy range both consult these, so the centre
 * is bit-exact machine pixels except exactly on transient edges. */
int crys_ws_edge_dirty(int side);

/* Per-tile-column streamer-late flag (relative column 0..31): set when
 * the gate found decoded-vs-NT disagreements in that column this frame
 * (the lag runs several columns deep on diagonal movement). The paint
 * copy range consults these so lagging columns stay decode-painted. */
int crys_ws_col_dirty(int rel);
/* 1 if the native pixel at picture column off (0..255), row y must be
 * kept over the decode: an opaque sprite covers it, or it falls
 * outside the location rectangle (where the machine shows its own
 * cyclic nametable and there is no decode to paint). */
int crys_ws_keep_native(int off, int y);

#endif /* CRYS_WS_H */
