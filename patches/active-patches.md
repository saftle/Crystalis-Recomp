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
