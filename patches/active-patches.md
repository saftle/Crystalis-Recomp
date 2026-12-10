# Active engine patches

Patches applied to `external/nesrecomp` by `setup.sh`, in filename order. See
[`README.md`](README.md) for the rules they must satisfy.

## 001_frame-state-capture.patch (active 2026-10-19)

- **What:** an opt-in copy of `ppu.ciram`, the 32 palette RAM entries and the
  8 KB pattern window, taken at **dot 1 of visible line 0**, plus four read-only
  accessors (`cyc_render_frame_nametable` / `_palette` / `_chr` / `_color`) and
  `cyc_render_capture_frame_state(bool)`. **77 insertions, 0 deletions.**
- **Why written:** the engine's live nametable/palette/CHR accessors return the
  **next** frame's state at a host callback on a frame boundary, because a game
  writes them in vblank and no callback sits inside that gap. The patch added an
  opt-in copy taken at line 0 instead.
  **What still uses it:** the widescreen compositor, `src/crys_ws.c`. With the
  live accessors the reconstruction disagreed with the machine's own background
  on more than half the picture, and no combination of the tile, attribute,
  pattern or page conventions fixed it — the problem was the frame, not a
  convention.
- **Blast radius:** none for a game that does not ask. One branch per line when
  off, and each accessor is then the identical live read.
- **Verified:** with the patch active, the reconstructed playfield agreed with
  the machine's own background capture on **188 of 61,440 pixels (0.31%)** over
  the 192 map rows of a town frame, and 184 and 197 on two more — inside the
  sibling project's 2% gate. **That reconstruction is not in the tree any more**
  (research §19.4): the map model reads the machine's own pixels rather than
  rebuilding them. What the patch still does is **load-bearing and directly
  measured**: the live nametable, palette and CHR accessors return the **next**
  frame's state at a frame boundary, and with the live ones the map strip
  disagreed with the machine's own background on **more than half the picture**
  (34,513 of 61,440 pixels), and no combination of the tile, attribute, pattern
  or page conventions fixed it — the problem was the frame, not a convention.
- **Three traps worth recording:**
  1. `runner/cyc/hw_ppu.c` is **mixed CRLF/LF in the index itself**
     (`git ls-files --eol` says `i/mixed`), so the hunk's context lines have to
     carry the CRs the file actually has or `git apply` cannot match them and
     reports only "patch does not apply". The hunk here is regenerated from the
     submodule with `git diff`, which is byte-faithful.
  2. Keep it a bare `-p1` diff. `setup.sh` uses `git apply`; `git am` would
     rewrite the submodule's history, which this project never does.
  3. The accessors fall back to the live read, so a mistake in the host's
     enabling is invisible in the diff and shows up as a reconstruction that is
     wrong in a way that looks like a convention error.
- **Afterlife:** upstreamable as-is. The patch file's header is written for the
  engine's maintainers; the project-side record is this file. It is the same
  technique already used twice in the same file for two other pieces of state.
- **Revive/drop:** if upstream grows a general per-frame snapshot, this becomes
  redundant and should be dropped, not kept alongside it.

## 002_game-default-audio-synthesis.patch (active 2026-12-10)

- **What:** one field on `CycHostExtras` — `audio_synthesis_default`, a
  `CycAudioSynthesis` value whose zero is the engine default (legacy) — and a
  seed in `cyc_sdl_prelaunch()`: before `config.ini` is loaded, the host
  copies the declared default into `s_set.audio_synthesis`. **12 insertions,
  0 deletions, 2 files.** Numbering note: the archived
  `002-window-follows-picture` is a different, dormant patch; the active
  series is numbered by application order.
- **Why written:** the band-limited synthesizer itself is already upstream
  at this pin, selectable per game with `cyc_set_audio_synthesis()` — but
  `apply_settings()` applies the saved `[Audio] Synthesis` setting at window
  creation, before the audio device opens, so a title's declared preference
  is silently overridden by the legacy default in the window while headless
  honours it: one binary, two sounds. This title ships the band-limited
  synthesis as its passive default (`src/crys_host_extras.c` declares it and
  requests it at power-on; `CRYS_AUDIO_SYNTH=legacy|boxcar` keeps the A/B).
- **Blast radius:** none for a game that declares nothing — the zero value
  is today's behaviour, and the seed runs before the config load, so a saved
  `Synthesis` key (the player's menu choice) always wins over the title's
  declaration.
- **Verified (2026-12-10, plan item 10 step 1):** headless frame logs
  byte-identical to the step-0 baseline with the feature in force (boot60
  and the 2,895-frame playthrough, SHA-256 unchanged); `--hash-out`
  byte-identical between band-limited (default) and `CRYS_AUDIO_SYNTH=legacy`
  over the playthrough; WAVs differ by exactly **31 samples** (the fixed
  lookahead; 2,312,097 vs 2,312,128), correlation 0.998661 at lag 0,
  RMS 671.6 vs 665.3, peak 8772 vs 8524. Windowed (xvfb, `--exit-after`):
  a keyless config persists `Synthesis = band-limited`; a config carrying
  `Synthesis = legacy` stays legacy. Both exit 0.
- **Afterlife:** upstreamable as-is — the companion to the upstream
  band-limited synthesizer that its saved selector always needed. Ported
  from the sister project (its patch 007) and renumbered; the patch file's
  header is written for the engine's maintainers.
- **Revive/drop:** if upstream grows a title-default synthesis declaration,
  this becomes redundant and should be dropped, not kept alongside it.

## 003_controller-clock-during-extra-scanlines.patch (active 2026-12-10)

- **What:** `apu_controller_cycle()` in `hw_apu.c` (the controller half of
  `apu_cycle_run()`, without the `apu.put` gate or any audio work), its
  prototype in `hw_internal.h`, and one `else` in `clock_cpu_devices()`
  (`hw_machine.c`): when the extra blank scanlines are active, clock the
  controller ports instead of leaving them frozen with the audio clock.
  **49 insertions, 0 deletions, 3 files.**
- **Why written:** `cyc_set_extra_scanlines()` freezes the APU clock
  across the added lines so the audio rate holds, but the pad's strobe
  latch and shift register live in the same call and froze with it. A
  poll landing in that window — an overclocked CPU reaches its poll
  sooner — then reads one bit sixteen times: a spurious press nobody
  made. This patch landed in the sister project after exactly that
  measurement on its select screen; it is ported here as the prerequisite
  for `crystalis.ppu-overclock`, whose MMC3 support needed no patch (the
  engine at this pin already accepts mappers 1, 2 and 4).
- **Blast radius:** none at stock timing. The new function is called only
  when `hw_extra_timing.active` is set, which only a non-zero
  extra-scanlines request sets; `apu_cycle()` itself is unchanged.
- **Verified (2026-12-10, plan item 10 step 3):** with the patch applied,
  the stock 2,895-frame playthrough frame log is **byte-identical** to the
  step-0 baseline (patch inert at stock timing). With 262 extra lines the
  total is 172,427,200 cycles (59,558/frame, ~2×) and the game still
  leaves the title on the scripted START — f2250 (pre-START) and f2500
  differ from stock by 17 and 13 pixels over 64, so no spurious press
  fired in the added window on this vector. The honest limit: Crystalis
  has no Bean-Ball-style held-menu vector yet, so the poll-in-window case
  itself is gated by the sister project's measurement of the identical
  code, plus stock inertness here.
- **Afterlife:** upstreamable as-is (console hardware, not audio).
  Ported from the sister project and renumbered; the patch file's header
  is written for the engine's maintainers.
- **Revive/drop:** if upstream splits the controller clock out of
  `apu_cycle()` itself, this becomes redundant and should be dropped.

## 004_menu-item-capacity.patch (active 2026-12-10)

- **What:** `s_items[128]` → `s_items[512]` in `runner/cyc/cyc_ui_menu.c`.
  **1 insertion, 1 deletion, 1 file.**
- **Why written:** the runtime menu's rows all share one fixed array —
  host rows first, then the game's `menu_items`, then the Mods rows, then
  Quit, Save states and Rewind — through an `add()` that silently
  returns when full. The sister project's cheat menu adds ~19 rows and
  never reaches the cap; this project's shipped cheat file expands to
  199 codes, which filled the array during the game's own rows and
  silently dropped every trailing host row, Save states included
  (reported from play, step 4 testing). 512 is still a fixed, trivially
  sized buffer; games with few rows are unaffected.
- **Blast radius:** capacity only. No row's content, order or handling
  changes; a menu that fit in 128 renders identically.
- **Verified (2026-12-10):** windowed menu screenshot (xvfb, TCP
  `window_size` + `menu open` + ui screenshot) with the full 199-row
  cheat file loaded shows the **System** section in the menu's section
  list — every System row (Quit, Save states, Rewind) is added after
  the game's rows, so the section's presence proves they fit. Stock
  frame-log gates for step 4 were run on the same build before this
  patch and are unaffected (the patch touches only menu construction).
- **Afterlife:** upstreamable as-is. The silent-drop behaviour is the
  real defect; a fuller fix (log on drop, or dynamic growth) is
  upstream's call.
- **Revive/drop:** if upstream sizes the array dynamically, drop this.

**Archived patches** are recorded in
[`archived/archived-patches.md`](archived/archived-patches.md), and `setup.sh`
does not apply them — it globs `patches/*.patch` one level deep.

**A note on its history, because it is the kind of thing that gets repeated.**
This patch was written on 2026-10-17 and archived on 2026-10-19: its only consumer
was a widescreen resolver, and that feature was removed on the measurement that
*this cartridge has no off-screen world to widen into*. That measurement was wrong.
The town's camera range is [-7, 257] with a 256-pixel view, and the game streams
the map's columns into the 32-column nametable as the camera moves. The map is
wider than the screen, the resolver is being rebuilt, and the patch was revived the
same day. The retraction is recorded in `docs/research.md`.
