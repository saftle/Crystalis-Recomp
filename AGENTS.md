# Crystalis NES Recompilation — Agent Manual

> Keep this file small (≤ ~200 lines). Present tense, one home per fact. Deep
> detail lives behind the links — this page is the router, not the chapters.
> (Structure follows the sister project, Super Dodgeball Recomp.)

NESRecomp recompiles the NES 6502 to C at build time; a cycle-accurate console
model runs it. **Not an emulator.** One cartridge: Crystalis (USA, Europe),
mapper 4 (MMC3), 256 KB PRG / 128 KB CHR, horizontal mirroring, 8 KB battery
NVRAM at `$6000-$7FFF` (all header-derived; payload CRC32 `BBE393DB`).

- **Recompiler** (`external/nesrecomp/recompiler/`): one labeled C block per ROM
  instruction, every bus cycle spelled out; control flow compiles to `goto`.
- **Cycle backend** (`external/nesrecomp/runner/cyc/`): 6502/PPU/APU/DMA/MMC3
  model + host; built into `build-cycle/nes_game`. The only play path.
- **`src/game.toml`** + **`src/cycle_seeds.txt`**: title, seed wiring
  (10,307 roots, 21 banks → 100% native), three content-keyed hook sites.
- **`src/crys_host_extras.c`**: crop (`present`), `--record-input` recorder,
  `CRYS_TRACE` scroll diagnostic, widescreen activation/compositor host side,
  band-limited audio default. Writes no guest state.
- **`src/crys_ws.c`**: widescreen — per-location ROM decode, absolute-camera
  latch snapshot, seam gate, margin sprites (captured + synthesised).
  Reads ROM/RAM only; isolated scopes restore the machine bit-for-bit.
- **`src/crys_recon.c`**: frame-capture playfield rebuild, retained as a
  diagnostic (the SDB-style reconstruction; shipped margins decode the
  location instead — see `docs/widescreen.md`).
- **`src/crys_display.c`** (+ `crys_crt_filter.c`, `crys_epx.c`,
  `crys_mmpx.c`, `crys_xbr.c`): picture filters — CRT/composite and the
  pixel-art upscaler, the last present stage over crop/widescreen output.
  Presentation only.
- **`src/crys_cheats.c`**: the cheat engine (RetroArch `.cht`, Game
  Genie / PAR / raw spellings, in-game Cheats menu, TCP `cheats`
  command). Separate unit because it is the one that **writes guest
  RAM**; everything armed ships off, so off is byte-identical to stock.
  Needs a `NESRECOMP_DEBUG_TCP=ON` build for the TCP command (the
  build-cycle tree is configured that way).
- **`src/crys_demo.c`** (+ `crys_demo_ui.cpp`): demo capture/replay
  (`.crysdemo` archives: anchor state + inputs + mod config; menu
  Replays section + ImGui browser, CLI `--demo-*`, TCP `demo` command).
  Records/replays guest state, never writes it. Not a replacement for
  `tools/play_record.sh` (see `docs/verification.md`).
- **`src/crys_flicker.c`**: remove-sprite-limit — redraws the presented
  picture from the background capture plus every live OAM sprite, no
  8-per-scanline limit. Presentation only (docs/verification.md has the
  measured scope and its honest limit).
- **`src/crys_diorama.c`**: diorama (2.5D) — the playfield re-presented
  as a tilted-floor scene through the engine voxel renderer; the
  bottom status band is restored after the render. Experimental,
  presentation only.
- **Engine**: submodule pinned at pristine `2cd4149` carrying exactly four
  additive patches, `001-frame-state-capture`,
  `002-game-default-audio-synthesis`,
  `003-controller-clock-during-extra-scanlines` and
  `004-menu-item-capacity` (applied by `setup.sh`).

- **Release builds** (`tools/release/`): one `release.sh` builds the four
  artifacts (Linux tarball, AppImage, Windows ZIP via mingw cross build,
  Flatpak) on this machine from the local ROM; nothing is published without
  an explicit `--publish`, and there is no release workflow in CI.

## Run it

```bash
./build_and_run.sh                    # windowed. add flags for headless
./build_and_run.sh --frames 3000 --ram-init zeros --miss-log tmp/miss.txt
```

- Headless needs `--mods-root build-cycle/mods` or mods stay off (that is the
  A/B); the window always reads the catalog beside the executable.
- Presentation is checked with `--present-out` (+`--present-every 1`);
  `--screenshot`/`--frame-log` never see mods. `--screenshot` stays 256×240.
- ROM goes in `roms/Crystalis (USA, Europe).nes` (gitignored).
- Always pass `--ram-init zeros` for comparable runs; `--save-file FILE`
  for headless battery persistence (bare headless saves nothing).
- Cheap invariant on every run: last line cycles/frame ≈ **29,780**
  (`341*262/3`). Not near it = not timing right; check that first.

## Ask first, always

1. Never install packages (apt/pip/snap/flatpak) without explicit approval.
2. Never recreate `venv/`; new deps go in `pyproject.toml` first, then
   `venv/bin/python3 -m pip install -e .`. One interpreter for `tools/`.
3. **Never commit without asking** — present what changed, then ask.
4. Never remove packages / download .debs / extract them without asking.
5. Never `git checkout HEAD -- <file>` or `git restore` a modified file —
   back up to `/tmp/` first. Never `git stash` or revert user work.
6. Never embed ROM-derived bytes in tracked source (addresses/sizes/hashes
   are facts and fine; tile/CHR/nametable dumps are not), and never commit
   multi-line disassembly excerpts in any form — mnemonics, hex bytes, or
   paraphrase listings. A routine is cited by address plus a one-line
   behaviour summary; the measurement record argues from the summary.
7. Never modify generated C in `build-cycle/` — fix the recompiler or
   `game.toml`. Never add a hook key as `bytes` — `length` + `crc32` only.
8. Never run blargg or the TAS harness without being asked (minutes;
   upstream's gates, not this project's).
9. Never patch the ROM header (`flags6=0x42` bit 1 is battery, not
   mirroring; horizontal is correct and identity-checked).

## House rules

- Check `git status` once at session start; work from the known state.
- Don't re-run tests that already passed — same binary, same inputs, same result.
- Don't re-read files you already read this session; move on.
- Track multi-step work with the session todo list; tick on verification.
- Never stop to narrate mid-task. The next tool call is the message; reply
  only when done, blocked, or waiting on a user decision.
- A number in these docs is a measurement, not a target. Re-measure before
  citing one across a change that could have moved it.
- Bug fixed? Encode the lesson as a present-tense rule in the right doc,
  delete the narrative. No changelog framing in AGENTS/plan.
- Pre-commit self-check: `git status --short` and
  `git ls-files | grep -Ei '\.(nes|png|ppm|bin|zip)$'` show no game blobs.
- **Commit subjects describe the diff, not the topic:** scope + artefact +
  effect (`play_record.sh: CRYS_MODS, to choose which mods a capture runs
  with`). Docs-only commits say `Docs:`. No bare plan-item numbers, no
  investigation descriptions, no research conclusions in the subject —
  findings go in the body. Read the subject against `git show --numstat`
  before committing.
- **House invariants** (RetroPortingToolKit): no stubs; fix the tool/
  config, not generated code; find the first divergence; classify the
  layer (codegen/runner/config/game logic); dispatch misses are blocking;
  align on hardware events, not frame numbers; unknown is allowed —
  guessing is worse. A green build is weak evidence; a green gate is
  stronger. Prove the harness can see the effect before trusting a negative.

## Verify a change

- `game.toml` / seeds / `CMakeLists.txt` change → rebuild + TAS diff +
  seeded-vs-unseeded frame-log `cmp` (see `docs/verification.md`).
- Anything else → **[docs/verification.md](docs/verification.md)**; pick the
  section for your area. State bytes decide; pixels don't.
- A malformed `game.toml` fails silently and the build still succeeds —
  validate every regen on the coverage line.
- Windowed and headless runs can be different machines — analyse a capture
  where it was made ([docs/known-issues.md](docs/known-issues.md)).

## Quick references

- **Keybinds:** A=Z, B=X, Select=\, Start=Return, arrows=d-pad (P1);
  gamepad A=a,b; B=x,y; Select=back; Start=start. Escape = launcher/menu;
  Tab = fast-forward; F8/F9 = save/load state; F11/F12 = fullscreen/screenshot.
- **Hook sites (3, content-keyed):** `$8331`/`$8380` (DrawMetasprite loop
  tops), `$8268` (entry) — all in `src/game.toml`, no `id`s, read-only.
- **Display:** crop 248×222 (8:4:0:14 off the status-bar box);
  widescreen 394/518/790 (16:9/21:9/32:9 from 222 rows), both off by
  default, mutually exclusive. Reveal does not exist (PPU is always
  256×240); widen is the §23 location decode (ahead included).
- **Vectors:** `crys_boot` (diagnostic), `crys_playthrough` (2,895f, §6),
  `crys_playthrough2` (14,434f: shop/save/death/restart, §10),
  `crys_start`, `crys_town_left/right` (camera holds). All need
  `--ram-init zeros`.
- **Invariants:** native 100% (seeds = hookability, not speed; 4.9%);
  co-sim picture median 15px / 1,085 gameplay frames, byte state diverges
  progressively from ~f215, every class understood, none visible.
- **Reproducing a bug:** find the first divergent frame vs MesenCE
  (`diff_tas.py`), classify the layer, fix the source not the symptom.

## Where things live

| Doc | For |
|---|---|
| [`README.md`](README.md) | players & contributors; quick start, ROM specs |
| [`docs/README.md`](docs/README.md) | docs index — current vs historical |
| [`docs/research.md`](docs/research.md) | deep record §1–§19 (+§20–23 stubs): measurements behind claims |
| [`docs/widescreen.md`](docs/widescreen.md) | widescreen: shipped decode (§23), superseded designs (§§20–22), traps |
| [`docs/plan.md`](docs/plan.md) | open items only; completed items brief, rationale in research |
| [`docs/verification.md`](docs/verification.md) | gate manual — co-sim, crop/widescreen checklists, harness traps |
| [`docs/known-issues.md`](docs/known-issues.md) | pitfalls: output paths, catalog, MesenCE sandbox, world-extent traps |
| [`docs/mesen-lua-api.md`](docs/mesen-lua-api.md) | MesenCE Lua API reference for oracle probes |
| [`tools/README.md`](tools/README.md) | every tool, one line each |
| [`patches/active-patches.md`](patches/active-patches.md) | the one active engine patch and its record |

## Environment essentials

- `venv/bin/python3` (Pillow+numpy) for everything in `tools/`; never mix
  with system `python3`. Two output traps: `--screenshot` writes the literal
  path too without `%`; every dump run gets its own `tmp/<what>/` folder.
- MesenCE is the prebuilt oracle at `external/mesence/Mesen` (gitignored);
  headless runs need xvfb-run + a sandbox owning binary + `settings.json`.
- `external/nesrecomp` tree is **expected dirty** with patches 001+002+003+004 only:
  `git -C external/nesrecomp diff --stat` must match
  `patches/active-patches.md` (139 insertions, 1 deletion, 9 files). Anything beyond
  that is ours to explain first. Never commit in submodules, and never
  edit `external/recomp-ui` in place — build it from the pinned revision.
- The build only *adds* to `build-cycle/mods/` (`copy_directory` merges; a
  deleted package lingers until removed by hand), and `state.toml` there is
  shared mutable state — `tools/play_record.sh` regenerates it per capture
  via `CRYS_MODS`, which is the selection a capture actually ran with.
- This repo's path contains a space (`Crystalis Recomp`) — quote every path
  expansion; use arrays for program+args. (`xvfb-run` word-splits it even
  when quoted; see known-issues.)
- First build ~35 min, nearly all recomp-ui. Not a hang.
