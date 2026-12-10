/*
 * crys_demo.h - the demo capture / replay system.
 *
 * A "Replays" feature: record a play session and replay it later from the same
 * point, with the same inputs. The capture is a single self-contained .crysdemo
 * file storing the machine state at recording start (the RNG anchor), the
 * input schedule, the mod configuration and metadata -- no screenshots, no
 * build environment, no external tools.
 *
 * Recording and replay both run inside the released game binary via three
 * surfaces: the in-game menu (Replays section), CLI options (--demo-record /
 * --demo-play / --demo-list) and TCP debug commands (demo_start / demo_stop /
 * demo_list / demo_load).
 *
 * The capture is a custom binary archive (no external dependencies -- the
 * engine's cyc_png.c deliberately has none, upstream README.md:354). It holds
 * four files: state.cycstate (the save state, the RNG anchor), inputs.input
 * (the recorded schedule), meta.json and mods/state.toml.
 *
 * Replay feeds inputs through cyc_session_logical_input(), a public API from
 * cyc_session.h, called from the frame_begin callback. This works in both the
 * headless and windowed hosts without modifying the submodule, because both
 * call it before cyc_session_frame_begin().
 *
 * This is a separate translation unit from crys_host_extras.c the same way
 * crys_cheats.c is: it is a different kind of thing. Cheats WRITE guest RAM; the
 * demo system READS and REPLAYS it. It shares nothing with the presentation
 * mods but the host extras struct.
 */
#pragma once

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Archive format magic and version. */
#define CRYS_DEMO_MAGIC "CRYSDEMO"
#define CRYS_DEMO_VERSION 1

/* Demo directory, beside the executable (resolved via
 * cyc_settings_default_path(), the same place the launcher keeps its config). */
#define CRYS_DEMO_DIR "replays"

/* Demo subsystem states. */
enum {
    CRYS_DEMO_IDLE      = 0,
    CRYS_DEMO_RECORDING = 1,
    CRYS_DEMO_PLAYING   = 2,
    CRYS_DEMO_PAUSED    = 3,   /* playback paused: watching a frozen frame */
};

/* One input step, same layout as cyc_host.c's InputStep (long frame; uint8_t
 * port, buttons). Kept here so the demo parser can live in this unit. */
typedef struct {
    long    frame;
    uint8_t port;
    uint8_t buttons;
} CrysInputStep;

/* ---- lifecycle, called from crys_host_extras.c ---- */

/* Power-on. Handles --demo-record (starts recording from frame 0) and
 * --demo-list (lists replays and exits). Called from crys_power_on. */
void crys_demo_power_on(void);

/* A frame is about to run. Feeds replay inputs when playing. Called from
 * crys_frame_begin, after the host's input commit and before cyc_run_frame. */
void crys_demo_frame_begin(void);

/* A frame finished. Currently a no-op, available for future per-frame work
 * (e.g. recording a screenshot marker). Called from crys_frame_end. */
void crys_demo_frame_end(void);

/* CLI option handler. Returns 1 when the option was ours and accepted, 0 when
 * it was ours and refused (the host exits 2), -1 when it was not ours. */
int crys_demo_option(const char *name, const char *value);

/* Register the demo TCP commands. Called from crys_cheats_tcp_setup, which is
 * the single tcp_setup callback CycHostExtras carries. */
void crys_demo_tcp_setup(void *ctx);

/* Destructor. Closes any in-progress recording (the only place that runs on a
 * window close as well as on --exit-after). */
void crys_demo_close(void);

/* ---- input recording bridge ----
 * The existing --record-input machinery in crys_host_extras.c (crys_input ->
 * crys_rec_write -> crys_rec_start/crys_rec_close) is reused by the demo system.
 * These are non-static so the demo unit can drive the recorder. */
bool crys_rec_start(const char *path);
void crys_rec_close(void);

/* ---- browser support (crys_demo_ui.cpp) ----
 * Exposed for the ImGui replay browser. crys_demo_dir fills a path buffer;
 * crys_demo_load_archive_path loads a replay by full path; crys_demo_start_name
 * starts recording with a given name; crys_demo_stop_save stops and packages.
 * crys_demo_state returns the current demo subsystem state. */
void crys_demo_dir(char *out, size_t n);
int crys_demo_load_archive_path(const char *path);
int crys_demo_start_name(const char *name);
int crys_demo_stop_save(void);
int crys_demo_state(void);
long crys_demo_current_frame(void);

/* Playback control (watch mode). */
void crys_demo_pause(void);
void crys_demo_resume(void);
void crys_demo_stop_playback(void);

/* Open the ImGui overlay browser. Called from the "Browse Replays" menu row
 * and the demo TCP "browse" command. Declared here (not crys_demo_ui.h) so
 * crys_demo.c, a C file, can call it. */
void crys_demo_ui_open(void);

/* ---- the in-game menu ----
 *
 * A "Replays" section: a single "Browse Replays" ACTION row that opens the
 * ImGui overlay (crys_demo_ui.cpp), plus Start Recording and Stop Recording.
 * recomp-ui derives its section list from the `section` string on each item,
 * so a "Replays" section appears with no engine and no recomp-ui change --
 * and a game that declares no items gets no section at all.
 *
 * The browser overlay lists .crysdemo files dynamically (scanned on open)
 * rather than as static menu rows, because cyc_ui_menu_create() copies
 * menu_items into a 128-entry array ONCE and never refreshes dynamic rows.
 *
 * section and key must not start with "cyc." -- that prefix is the host's. */
const struct RecompRuntimeUiItem *crys_demo_menu_items(size_t *count);
const struct RecompRuntimeUiCallbacks *crys_demo_menu_callbacks(void);

/* Menu action/dispatch helpers, called by the combined dispatcher in
 * crys_host_extras.c. */
int crys_demo_menu_run_action(void *ctx, const struct RecompRuntimeUiItem *item);
int crys_demo_menu_is_enabled(void *ctx, const struct RecompRuntimeUiItem *item);

#ifdef __cplusplus
}
#endif