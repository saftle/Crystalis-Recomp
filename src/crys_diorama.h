/*
 * crys_diorama.h - what crys_host_extras.c calls in crys_diorama.c.
 *
 * The diorama view is its own translation unit, like crys_cheats.c,
 * because it is a different kind of consumer of the host: it takes
 * the present chain's output (the stock picture or widescreen's
 * canvas, after sprite-limit redraw) and re-presents it as a 2.5D
 * scene through the engine's voxel renderer. It shares nothing with
 * the other presentation mods but the wiring. Ported from the sister
 * project's diorama; crys_diorama.c's header lists the Crystalis
 * profile differences (bottom status band, page-clear visibility,
 * no culled-object cards at v0).
 */
#pragma once

#include <stdint.h>

/* View `in` as a diorama when the feature is on. Returns `in`
 * unchanged whenever it declines (feature off, page-clear frames per
 * the profile's visible gate, any width v0 does not take) --
 * callers keep no special case for it. */
const uint32_t *crys_diorama_present(const uint32_t *in, int *width, int *height);

/* CycHostExtras.event, verbatim signature: gameplay SDL events with the
 * owning controller player index. Feeds the scene's orbit camera. */
void crys_diorama_event(void *ctx, const void *event, int player);

/* Mod activation/reset callbacks for the "crystalis.diorama" plugin.
 * The reset callback runs before every activation pass, so a disabled
 * feature always lands on a disarmed view. */
void crys_diorama_enable(void);
void crys_diorama_disable(void);

/* Host options. Returns 1 when the option was ours and accepted, 0
 * when ours and refused (the host exits 2), -1 when it was not ours. */
int crys_diorama_option(const char *name, const char *value);

/* CRYS_TRACE=1 handed over at power-on. */
void crys_diorama_set_trace(int on);

int crys_diorama_enabled(void);
