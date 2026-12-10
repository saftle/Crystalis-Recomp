/*
 * crys_flicker.h - the remove-sprite-limit feature.
 *
 * Crystalis loses sprites to the NES's 8-sprites-per-scanline hardware
 * limit on 91 frames of the recorded playthrough (peak 19 on a line,
 * all in the overworld after the cave): sprites in OAM past the eighth
 * on a scanline are simply not drawn by the PPU.
 *
 * The fix redraws the presented picture from the machine's own
 * sprite-free background capture plus *every* OAM sprite the game
 * emitted, with no scanline limit and in OAM priority order. It reads
 * live OAM at present time -- the same list the PPU drew from -- so
 * persistence, hiding and ordering are the game's own, and the frame
 * log is byte-identical with the feature on or off.
 *
 * Honest limit, measured: the game's DrawMetasprite cursor wraps past
 * slot 63 on 29 frames of the playthrough (63 visible slots), and the
 * parts after the wrap were never computed into OAM at all. Those
 * cannot be recovered from OAM; recovering them would need the
 * sister project's cursor-pinning capture (its game builds its sprite
 * list over two frames; Crystalis rebuilds OAM every frame, so a
 * captured-list presentation ghosts sprites the game has since hidden
 * -- measured, then discarded). This feature fixes the hardware-limit
 * drops only, which is the part players actually see flicker.
 */
#ifndef CRYS_FLICKER_H
#define CRYS_FLICKER_H

#include <stdint.h>

/* Mod activation/reset callbacks for "crystalis.remove-sprite-limit".
 * The reset callback runs before every activation pass, so a disabled
 * feature never leaves the redraw armed. */
void crys_flicker_enable(void);
void crys_flicker_disable(void);

/* Present-stage redraw: the background capture plus every live OAM
 * sprite, no scanline limit. At stock width returns our own 256x240
 * picture; on a wide canvas returns a copy of the compositor's canvas
 * with only OAM sprite pixels blitted at the native origin (native
 * columns 0..7 skipped, background never stamped -- so the
 * widescreen decode and its redraw-edges paint survive underneath).
 * Returns `src` unchanged whenever the feature is off or no
 * background capture exists. */
const uint32_t *crys_flicker_stamp(const uint32_t *src, int w, int h);

/* Host option (--remove-sprite-limit). Returns 1 when the option was
 * ours and accepted, 0 when ours and refused (the host exits 2), -1
 * when it was not ours at all. */
int crys_flicker_option(const char *name, const char *value);

/* One line at exit, under CRYS_TRACE=1. */
void crys_flicker_report(void);

#endif /* CRYS_FLICKER_H */
