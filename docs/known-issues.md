# Known Issues & Pitfalls

Environment, process and engine facts that cost real time and are not bugs
in the game. Bug narratives live in [`research.md`](research.md); gate
failures live in [`verification.md`](verification.md) and
[`plan.md`](plan.md). This file is the "why did my run do that" reference.

## The two output-path traps

- **`--screenshot PATH` writes `PATH` *and* `PATH_<index>.png`** when PATH
  has no `%` directive. Use an explicit `%05d` pattern; expect the stray
  literal file alongside it.
- **Every screenshot/frame-dump run gets its own subfolder under `tmp/`**
  (`tmp/<what-it-is>/`), never the shared top level and never an existing
  investigation's folder. Delete the folder when the investigation is over,
  and say what it was before you do. Nothing a reproduction depends on
  lives in `tmp/`: vectors go in `tas/vectors/`, analysis scripts backing a
  research claim go in `tools/`, and any path in a research command must
  exist in a fresh clone.

## `--present-every` is not a screenshot-density knob

It decides how often the frame is presented at all, and the compositor
only runs on a presented frame. Every "drawn"/"composed" figure is a
stride-1 figure; a figure at another stride is not a regression, it is
meaningless.

## A capture's config does not carry the player's input map

`play_record.sh` writes the window config from scratch so the *picture*
cannot drift with the launcher — but bindings decide who can play, and they
are not picture state. The compiled defaults put player 1 on the keyboard
and player 2 on a gamepad with no keyboard keys, so a launcher-configured
keyboard player 2 is unbound in a capture: P2 keys work in game, do
nothing while recording, and the vector comes out P1-only (check for `2:`
lines). The sister project fixed this by copying the input sections from
the launcher config (`SDB_BINDINGS=launcher`); porting that copy is plan
item 9. Until then, capture P2 play with the default bindings or accept
P1-only vectors from a custom-configured launcher.

## `--present-out` indexes one frame ahead of the trace

Capture file `N` holds host frame `N+1`; a frame's native block sits at
`x0[N-1]` or `x0[N]` depending on host. Tools pairing a capture with a
trace line take the union of the candidate windows **and** require the
narrow reading to be clean, or being off by one disguises itself as
band/seam failures (the sister project learned this the long way; the
`ws_*` tools here hedge the same way). `--load-state` also restarts the
mod's frame counter at 0, so trace windows are relative to the loaded
frame, not the host frame number.

## Every mod toggle re-runs every reset callback

Toggling *any* feature in the in-game menu runs a full activation pass:
all reset callbacks, then all committed plugins. So toggling the crop
re-runs the widescreen disable/enable path, and `crys_ws_disable` clears
the margin-sprite records (`crys_ws_sprites_set_enabled(0)`) even though
nobody touched widescreen — the margins then refill over the next second
of play. The sister project measured the identical mechanism on the same
engine (71 parts → 0 for four frames → 28 → 59, game paused throughout).
If margins blank after an unrelated toggle, that is the cause, not a
capture bug; the exit counters will not show it, only per-frame traces do.

## Determinism flags

- Always pass `--ram-init zeros` for comparable runs (default is
  `pattern`). Every tracked vector was recorded with `zeros`; without it,
  a replay walks a completely different path (research §11).
- Battery saves persist headlessly **only** with an explicit
  `--save-file FILE`. A bare headless run silently saves nothing.
  `--no-save` disables both.
- `--frames` after `--load-state` is the **total**, not frames after the
  load. `--save-state M` saves after frame M ran (header carries M+1).

## Mod catalog traps

- A headless run reads **no mods without `--mods-root`**; the window reads
  `build-cycle/mods` unconditionally. Omit it and a feature silently stays
  off — and a save-state comparison comes out 122,960 bytes short
  (research §16.4). `play_record.sh` snapshots the catalog per capture and
  generates the selection (`CRYS_MODS`; unset = stock) into both the
  capture's catalog and `build-cycle/mods`.
- `copy_directory` only **adds**: a package deleted from `mods/` lingers in
  `build-cycle/mods/` until removed by hand, and a `state.toml` naming an
  unknown feature hard-fails the catalog.
- `[feature.values]` binds to the `[[feature]]` immediately above it. Put
  it after the wrong feature and the option is silently dropped.
- One `nes_game` per mods directory. Never run two against one catalog.

## Windowed and headless runs can be different games

Measured on the sister project and **not** re-derived here (research §16
measures only that anchored replays match their window: 3 captures, 0
differing guest bytes at +9 frames, all anchored on the title screen).
Do not assume a headless replay of a windowed capture reproduces it.
Analyse a capture where it was made — `trace.log` is ground truth.
Related, measured here: the anchor lands 3–5 frames late (never a constant;
`anchor.json` holds the server-reported frame), and two states cannot be
taken closer than ~6 frames apart, so the probe cannot reliably reach the
clean window. Close capture windows normally, never `SIGKILL` — the input
trailer is written from the destructor.

## The title screen is on an attract timer

On screen roughly frames 2250–2505 of an idle boot; input outside that
window is ignored, not queued. Measured route: START at frame 2400 leaves
the title, story intro ~3100, naming keyboard ~5400 (START skips it).
Hand-written vectors fail here silently — record with
`tools/play_record.sh` (`--record-input` logs what the guest read).

## A malformed `game.toml` fails silently

If the TOML does not parse, the recompiler falls back to defaults and the
build still succeeds. Validate every regen on the coverage line (resolved
entries, no "could not load game config"). TOML tables do not extend:
`addr = 0x1234, bank = 0` on one line is invalid and drops the entry.
Hook sites: never key by `bytes` (commits ROM-derived bytes) — use
`length` + `crc32`. Sites declare no `id` (sharing fails validation).

## Do not patch the ROM header

`flags6 = 0x42`: bit 1 is the battery bit, not a mirroring bit. Mirroring
is horizontal (bit 0 = 0; the ROM's single `STA $A000` at `$F2D3` selects
it). Patching the header changes `nes_cart_identity`, which generated code
and the runtime image check are keyed to.

## Build traps that look like other bugs

- `-DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2` and
  `-DNESRECOMP_RECOMP_UI="$PWD/external/recomp-ui"` are both load-bearing
  (vendored SDL2 is Windows-only; auto-detect looks in the wrong place and
  the build *succeeds* without the launcher). Both scripts pass them.
- Missing the launcher looks healthy. Check the window actually has one.
- A seeds-only edit does not reconfigure: CMake does not watch
  `cycle_seeds.txt`. A sub-second "build" after a seeds change regenerated
  nothing (see verification.md).
- `output_prefix` is inert in a cycle build; generated files are always
  `game_cyc.c` / `game_cyc_bNN.c`. Most legacy `game.toml` directives are
  parsed then ignored by `cyc_codegen.c` — do not copy them from an older
  port expecting them to work.

## MesenCE invocation traps

- **Never run `Mesen` bare** (opens a GUI). Headless means `--testRunner`
  plus a Lua script; `--version` is not a flag. `--testRunner` stdout
  carries no logs — scripts write files via `io.open`.
- **The sandbox must own the executable.** MesenCE reads `settings.json`
  from beside the binary, not `$HOME`. `run_frames.sh`/`run_tas.py` copy
  binary + `.so`s + settings into a temp dir.
- **`xvfb-run` word-splits a program path containing spaces** (this repo's
  path has one) even when quoted. `cd` into the sandbox, run `./Mesen`,
  pass an absolute ROM path.
- `emu.resume()`/`emu.reset()` crash with exit 255 in `--testRunner`.
- `settings.json` has a UTF-8 BOM (`encoding='utf-8-sig'`), and
  `PpuExtraScanlinesBeforeNmi` exists under both `Nes` and `Snes` — scope
  JSON reads to the section.
- Required settings: `EnableTestMode`, `AllowIoOsAccess`,
  `ScriptTimeout: 60`, `Nes.RamPowerOnState: AllZeros` (match
  `--ram-init zeros`), remove `mesen.lock`.

## Model notes (cycle backend, verified)

- **99.8% → 100% native is informational, never a gate.** Seeds buy
  hookability, not speed (4.9% over 10,000 frames; the LLE PPU is the
  bottleneck). A hook site only exists in recompiled code: at an
  unreached address it compiles, binds, reports a callback count, and
  never fires. Seed from the deepest route you have, never a boot
  (boot-only roots overlapped a playthrough by exactly one address).
- Sprite palette entry-0 bytes read stale power-on bytes in snapshots
  (hardware mirrors them to the backdrop). Masked in `diff_tas.py`.
- Uninitialised CIRAM differs at power-on (`--ram-init` covers CPU RAM
  only); byte-exact from frame 3.
- `cyc_render_line_scroll_y()` is **wrong by +3 coarse rows on 144 of 192
  playfield lines** on this cart (research §4.11.1, plan item 6b). The
  shipped widescreen does not use it for placement; `CRYS_TRACE`'s y
  column reads through it and is not evidence about vertical extent.
- Battery save block 2 (player position) is erased by the game itself on
  every cold boot, on hardware too (research §7). Not an emulator bug;
  do not "fix" it.
- **Never publish the generated C.** Codegen folds constant ROM bytes into
  immediates; publish verification, not translation.
- `dotnet` is not installed here, so MesenCE builds only from the prebuilt
  binary at `external/mesence/Mesen`.

## World-extent traps (the expensive ones)

- Never infer world extent from which nametable pages differ (the two
  physical pages under horizontal mirroring are the *vertical* pair), from
  the nametable's capacity, or from a camera/scroll range. All three were
  done here; all three were wrong (research §4.7–§4.9, §18–§19).
- The settling test is one build: does the picture shift by the camera
  delta? (`tools/world_extent.py`, signed shifts — one-sided reads as
  "no peak, so wider", which is how the 499-column claim survived.)
- Measure on a map that pans, never on a boot. Sample every frame
  (`crys_frame_end`), scan every scanline (the game splits scroll
  mid-frame; rows 0/239 are two of several bands, one of them the status
  bar's). Full procedure: research §4.7 and `widescreen.md`.
