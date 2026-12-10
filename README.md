# Crystalis Recomp

**Crystalis** (*Nihon Tōken Densetsu: Ninja Ryūkenden*, NES, 1989) recompiled to
native C and running on your PC.

Not an emulator. The cartridge's 6502 machine code is translated to C at build
time — one labelled block per ROM instruction, with every CPU cycle's bus
activity written out — then compiled to native code and run against a
cycle-accurate model of the console: 6502, PPU, APU, DMAs and the MMC3 mapper.
There is no interpreter in the hot path and nothing is decoded at runtime.

You bring the ROM. Nothing from the cartridge ships here.

| | |
|---|---|
| **Runs** | boots, plays the intro, reaches the `CRYSTALIS` title screen and its `START / CONTINUE` menu by frame 2500 |
| **Timing** | ~29,780 cycles/frame against an NTSC model value of 29,780.5 |
| **Verified against** | MesenCE 2.2.1 — a 60-frame boot (CIRAM and OAM byte-exact) **and** a full 2,895-frame played session through a dungeon to the town |
| **Mods** | two, both off by default — an overscan crop and a widescreen feature (16:9 / 21:9 / 32:9) with the map in the side margins |
| **Engine patches** | one, strictly additive and upstreamable as-is |

Built with [NESRecomp](https://github.com/mstan/nesrecomp) by Matthew Stanley.
Framework questions belong upstream; game-specific issues belong here.
**This port is in active development; expect rough edges.**

> **Fan project.** Unaffiliated with and not endorsed by any rights holder — see
> [Legal and project notices](#legal-and-project-notices). No game content is
> included; you supply your own legally obtained ROM. Built with substantial AI
> assistance — see the [AI disclosure](#ai-disclosure).

---

# Playing

## Quick start

```bash
# 1. Drop your legally obtained ROM here:
#      roms/Crystalis (USA, Europe).nes
#      CRC-32 BBE393DB (payload after the 16-byte header)
#      SHA-1  b96979921e09a1037a3de17d86f88a119d1a495a

# 2. One-time setup: submodules, engine, the launcher, MesenCE, first build
./setup.sh

# 3. Build and play
./build_and_run.sh
```

The window opens on the launcher — a settings dashboard from
[recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui) where you set
display, audio and per-player bindings before the game starts. Press **Play**, or
**Escape** to skip straight in. Once the game is running, **Escape** opens the
in-game menu (display, audio, save states, quit).

`setup.sh` needs a C++ compiler, CMake, `make`, SDL2 development headers and
`xvfb-run`. It prints exactly what is missing and stops rather than failing later.

**The first build takes about 35 minutes**, nearly all of it compiling the
launcher's UI. That is not a hang.

<details>
<summary><b>Just here to play, or curious how it works? Pick your route.</b></summary>

- **Just playing** — you are done. `./build_and_run.sh`.
- **Building on it** — [Repository layout](#repository-layout) ·
  [headless and scripted runs](#headless-and-scripted-runs) ·
  [verification](#verification) · **[AGENTS.md](AGENTS.md)**, which is the
  operating manual for coding agents on this repo.
- **Curious how a recomp works** — [This is a recompiler, not an emulator](#this-is-a-recompiler-not-an-emulator).
- **Ambitious** — [`docs/plan.md`](docs/plan.md), which says plainly what is not
  done yet and why.

</details>

## Controls

| NES button | Keyboard | Gamepad 1 |
|---|---|---|
| A | Z | a |
| B | X | x |
| Select | `\` | back |
| Start | Return | start |
| Up / Down / Left / Right | Arrow keys | d-pad |

| Key | |
|---|---|
| **Escape** | launcher before boot · in-game menu during play |
| **Tab** | fast-forward |
| **F8 / F9** | save state · load state |
| **F11 / F12** | fullscreen · screenshot |

All rebindable in the launcher and persisted to `build-cycle/config.ini` beside the
executable — delete that file to restore defaults. Player 1 defaults to the
keyboard and player 2 to the controller.

To build the window without the launcher and in-game menu at all:

```bash
NESRECOMP_RECOMP_UI=OFF ./build_and_run.sh
```

## What is and is not finished

**Works:** boot, the full intro sequence, and the title screen with a readable
`START / CONTINUE` menu, all rendered by the recompiled build against cycle
accurate hardware timing.

**Not done, in order of how much it matters:**

- **Verification covers two playthroughs, and its state is not byte-exact over
  them.** The gate **passes**: over 2,895 recorded frames the two sides look
  identical and CIRAM stays within 16 bytes on 97.7% of frames; a second,
  14,434-frame route (shop, save, death, restart) agrees to a median of 15
  differing pixels over 1,085 gameplay frames. The documented RNG risk did **not**
  materialise. But the byte state does diverge progressively from frame ~215 —
  every class of it is understood and none of it is visible, which is not the
  same as correct ([`docs/research.md` §6.5](docs/research.md)).
- **Input reaches the guest, by measurement rather than by inspection.** Two
  recorded sessions, reaching the title menu, naming, a dungeon, a shop, a save,
  a death and a reload ([`docs/research.md` §6](docs/research.md)).
- **100% native coverage, and that is barely a speed result.** Seeds took it from
  5.9% to 100% — worth 4.9%, because the PPU is the bottleneck and always was.
  What they really bought is *hookability*: a mod hook only exists in recompiled
  code, so at 5.9% no mod could be written against this ROM at all.
  Seeding from a boot is not enough — boot-only roots and the playthrough's
  overlapped by exactly one address.
  [`docs/research.md` §3](docs/research.md).
- **Two display mods ship, and one of them is a wide canvas.** The
  `crystalis.overscan-crop` package presents the game's own 248×222 rectangle of
  the picture instead of all 256×240 — what an emulator's overscan removal does.
  The rectangle is asymmetric because the right margin does not exist: the game's
  box closes on the last column. The `crystalis.widescreen` package presents
  16:9 / 21:9 / 32:9 instead, with the map in the side margins.

  **The map in the margins is the location itself, decoded from ROM** at the
  camera's absolute position — ahead of the camera included — and the centre
  of a wide frame is pixel-for-pixel the unmodded game. A location is a grid
  of 256×240 screens; the game streams it through the 32-column nametable as
  the camera walks, and the wide canvas simply shows the neighbouring screens
  the window is not holding ([`docs/research.md` §23](docs/research.md)).

  **That question was answered wrongly three times here**, and the corrections
  are worth reading, because they are all the same mistake: a camera or scroll
  range is a statement about the **window**, never about the **map**. It was
  ruled out on a boot (which does not pan), un-ruled-out on a camera range (which
  states nothing about the map), and ruled out again from a walk whose camera
  stood still. The rule, the measurements and all three corrections are in
  [`docs/research.md` §18–§20](docs/research.md).

---

# How it works

## This is a recompiler, not an emulator

The ROM's machine code becomes C at build time. Two consequences shape everything
else in this repo:

**The picture is the machine's, not a reconstruction.** The verification that
matters is state comparison against an accurate emulator, byte for byte, per
video frame — not screenshots that happen to look similar. Pixel comparison
across renderers never matches exactly, because palette emulation differs, so it
is for eyeballing only and state bytes decide.

**The game's own behaviour is available to be read.** RAM the guest wrote is the
guest's, and any future mod would be built by hooking the game at its own
decisions rather than by watching pixels go by.

The cost is that recompilation is one-way. The toolchain goes ROM → C and there is
no C → ROM path. Which is also why this repository contains **no ROM and no assets
extracted from one** — addresses, sizes and hashes are facts about a cartridge and
are fine; bulk game bytes are not.

## Repository layout

| Path | |
|---|---|
| [`src/game.toml`](src/game.toml) | Recompiler config. A window title, the seed-file wiring, the margin-sprite hook sites, and a comment recording why every other key is absent |
| `CMakeLists.txt` | The game project. Wraps the engine's own project file and adds what that file cannot express, which is why the submodule needs no edits |
| `external/nesrecomp/` | Pinned engine submodule — tracks pristine `origin/master`, with one strictly additive patch applied on top |
| `external/recomp-ui/` | Pinned launcher and in-game menu |
| `external/mesence/` | MesenCE, the reference emulator. Fetched at setup, gitignored |
| `roms/` | Your ROM goes here (gitignored) |
| `docs/` | [`research.md`](docs/research.md) (the measurements), [`plan.md`](docs/plan.md) (what is open) |
| [`src/crys_host_extras.c`](src/crys_host_extras.c) | Game-specific host code — the overscan crop, the playthrough recorder, the `CRYS_TRACE` scroll diagnostic (summary / per frame / per scanline), and the widescreen feature's activation |
| [`src/crys_ws.c`](src/crys_ws.c) | The widescreen feature itself — the per-location ROM decode, the absolute camera snapshot, the seam gate |
| [`src/crys_recon.c`](src/crys_recon.c) | The playfield rebuilt from the frame's own state — the reconstruction retained as a diagnostic (the shipped margins decode the location from ROM instead) |
| [`mods/packages/`](mods/packages/) | Two packages, both off by default: `crystalis.overscan-crop` (the game's own 248×222 rectangle, measured) and `crystalis.widescreen` (16:9 / 21:9 / 32:9, with the map in the margins) |
| [`tools/play_record.sh`](tools/play_record.sh) | Plays the game in a window and records the session as a replayable vector **plus a save state**, so the capture pins the machine and a replay can be checked. Mod selection is generated per run (`CRYS_MODS=` stock 4:3, `CRYS_MODS=widescreen` wide canvas) instead of inherited from the last session |
| [`tools/state/`](tools/state/) | Takes that save state out of a running window, and compares a replay against it |
| `tools/tas/` | The co-simulation harness — `run_tas.py`, `diff_tas.py`, `cycframe.py`, the vector converters |
| `tools/frame_gen/` | MesenCE frame export and the oracle Lua probes |
| `tools/compare_frames.py` | Palette-index frame comparison (informational only) |
| `venv/` | The interpreter for everything in `tools/` — Pillow + numpy |
| `tas/vectors/` | Recorded input vectors — including `crys_playthrough.input`, the 2,895-frame played session the co-simulation result is reproducible from |
| `build-cycle/` | The build. Gitignored; holds the per-instruction generated C and `nes_game` |

### Project tree

```
Crystalis Recomp/
├── roms/                          # your ROM goes here (gitignored)
├── src/
│   ├── game.toml                  # recompiler config: title, seeds, sprite hook sites
│   ├── crys_host_extras.c         # crop, recorder, scroll diagnostic, widescreen hookup
│   ├── crys_ws.c                  # the widescreen feature: the ROM decode and the gate
│   └── crys_recon.c               # frame-capture playfield rebuild (diagnostic)
├── external/
│   ├── nesrecomp/                 # engine (pinned submodule, one patch on top)
│   ├── recomp-ui/                 # launcher + in-game menu (pinned submodule)
│   └── mesence/                   # MesenCE oracle (gitignored, fetched at setup)
├── mods/packages/                  # crystalis.overscan-crop + crystalis.widescreen
├── tools/
│   ├── play_record.sh             # play in a window, record the session
│   └── state/                     # save-state anchors: pin the machine, not just the inputs
├── tas/vectors/                   # recorded input vectors
├── build-cycle/                   # the build (gitignored)
├── patches/                       # engine patches — one active, one archived
├── docs/                          # research.md, plan.md
├── setup.sh · build_and_run.sh · CMakeLists.txt
├── AGENTS.md                      # operating manual for coding agents
└── README.md
```

## Headless and scripted runs

```bash
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" [flags]
```

| Flag | |
|---|---|
| `--frames N` `--input FILE` `--screenshot PATH` | imply headless |
| `--ram-init zeros` | **pass this on every comparison run.** Pattern RAM otherwise, and two runs are not comparable |
| `--shot-every N --screenshot PATH` | the machine's native 256×240 frame — **always 256×240, even with the overscan crop on**, because this is the co-simulation path |
| `--present-out PATH --present-every N` | writes what the **window** would show, crop included — the only path that can ever exercise a presentation mod |
| `--crop WHAT` | `L:T:R:B` pixels, `game` for this cartridge's rectangle, or `off`; overrides the mod selection |
| `--mods-root DIR` | the mod catalog. **A headless run reads no mods without it**, so a feature enabled in `state.toml` silently stays off |
| `--frame-log-at mesen --frame-log FILE` | per-frame state snapshots (RAM, CIRAM, palette, OAM, picture indices) for co-simulation |
| `--mem-frame N --mem-out FILE` | memory dump at a frame |
| `--miss-log FILE` | lists ROM addresses that ran on the interpreter, as `4k:<bank>:<addr> <count>` — the input to `src/cycle_seeds.txt` |
| `--frame-shift N` | `diff_tas.py` only: pin the **state** alignment instead of measuring it |
| `--pic-tol N` | `diff_tas.py` only: the per-channel RGB tolerance for the picture layer (default 64) |
| `--record-input FILE` | records the played session to FILE as a replayable `--input` vector |
| `--load-state FILE` | start from a save state and **continue at the frame it carries**, so `--frames` stays the total |
| `--save-state N:FILE` | write one **after** frame N ran — the header records N+1, so window frame F is `--save-state F-1` |
| `--save-file FILE` | headless battery-save persistence. A bare headless run saves nothing |
| `--align 0-3` | snapshot alignment |

A worked smoke run — 3000 frames, a screenshot every 500, and the interpreter
miss log that becomes the seed file:

```bash
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 3000 --ram-init zeros --miss-log tmp/coverage/miss.txt \
  --shot-every 500 --screenshot tmp/coverage/shot_%05d.png
```

Its output ends with:

```
ppu: implementation=LLE (build-fixed)
mode=native frames=3000 cycles=89339117 native_cycles=89330766 (100.0%)
  interpreted: ROM 6 (0.0%, add to cycle_seed_file)  RAM 8338 (0.0%)
```

`cycles / 3000 = 29,779.7` against an NTSC model value of `341 × 262 / 3 =
29,780.5`. **If that number is not close to 29,780, the build is not timing
right** — it is the single cheapest thing to check on any run.

Two gotchas that cost time here:

- **`--screenshot` writes the literal path *and* an indexed variant** when the
  path contains no `%` directive. `--screenshot tmp/x/shot.png` produces
  `shot.png` **and** `shot.png_02500.png`. Use an explicit `%05d` pattern and
  expect the stray literal file alongside it.
- **`--present-every N` is a present interval, not a screenshot density knob.** It
  decides how often the frame is presented at all, and the compositor only runs
  when something presents. Every "drawn"/"composed" figure is a stride-1 figure; a
  figure taken at another stride is not a regression, it is meaningless.

---

# Notes from the trenches

*Recorded because each of these has already cost time in this project, which
means the next person will otherwise pay it again.*

- **Pass `-DSDL2_DIR` on a windowed Linux build.** The engine vendors an SDL2 that
  ships Windows libraries only — `lib/x64/SDL2.lib`, no `.so` — and its config file
  claims `SDL2_FOUND TRUE` unconditionally. Because the engine prepends it to
  `CMAKE_PREFIX_PATH`, the default search finds the Windows import lib and the
  link fails. `build_and_run.sh` and `setup.sh` both pass it; that is
  load-bearing, not tidiness.
- **Pass `-DNESRECOMP_RECOMP_UI` explicitly.** The engine's auto-detect only looks
  in `${CMAKE_SOURCE_DIR}/recomp-ui`. Ours is at `external/recomp-ui`. Miss it and
  the build **succeeds** — you just get a window with no launcher and no in-game
  menu.
- **Native share is not a gate, and seeds are barely a speed fix.** Coverage was
  5.9% before seeding and 100% after; the run got 4.9% faster, because the LLE PPU
  is the bottleneck and the interpreter never was. What the seeds actually buy is
  *hookability*: a `[[mod_function_hook]]` site only exists in recompiled code, so
  at 5.9% a hook at an unreached address compiles, binds, reports a callback
  count, and never fires — looking completely healthy the whole time.
- **A build that falls back to default config is the worst failure mode here.**
  A malformed `game.toml` is parsed, ignored, and the build still succeeds. Check
  the coverage line on every regen for resolved entries and no "could not load
  game config".
- **Header bits are not read the way they look.** `flags6 = 0x42` appears to
  encode vertical mirroring if you read `0x42 & 3`, because bit 1 is the *battery*
  bit. Nametable arrangement is bit 0 alone, and it is 0 — horizontal, which the
  ROM confirms on its own at `$F2D3`. See [`docs/research.md` §1](docs/research.md).
- **Prove the harness can see the effect first.** A negative result from a tool
  that has never been tested against a known positive is not a negative result.
  Before trusting any comparison this project builds, make it fail on purpose.

---

# ROM, references and notices

## ROM specifications

| Property | Value |
|---|---|
| Path | `roms/Crystalis (USA, Europe).nes` |
| Format | iNES 2.0 |
| Mapper | **4 (MMC3)** |
| PRG ROM | 256 KB (16 × 16 KB) |
| CHR ROM | 128 KB (16 × 8 KB) |
| Mirroring | Horizontal |
| Battery | Yes — 8 KB NVRAM at `$6000-$7FFF` |
| TV system | NTSC |
| Payload CRC-32 | `BBE393DB` |
| Payload SHA-1 | `b96979921e09a1037a3de17d86f88a119d1a495a` |
| File size | 393,232 bytes (16-byte header + 393,216 data) |

## Developer docs

| | |
|---|---|
| [`AGENTS.md`](AGENTS.md) | The operating manual for coding agents: rules, invariants, known traps, verification discipline |
| [`docs/research.md`](docs/research.md) | Measurements, with the command that produced each |
| [`docs/plan.md`](docs/plan.md) | What is open, in priority order, with what would close it |
| [`patches/active-patches.md`](patches/active-patches.md) | Engine patches — one active, and the record of it |

## References

- **NESRecomp** — <https://github.com/mstan/nesrecomp>. The engine.
  `runner/cyc/PROJECTS.md` is the integration contract.
- **recomp-ui** — <https://github.com/RetroPortingToolKit/recomp-ui>. The launcher.
- **MesenCE** — <https://github.com/nesdev-org/MesenCE>. The reference emulator.
- **RetroPortingToolKit docs** — <https://github.com/RetroPortingToolKit/RetroPortingToolkit.com/tree/main/data/docs>.
  House invariants, verification rituals and failure modes; reproduced in `AGENTS.md`.
- **NESdev Wiki** — <https://www.nesdev.org/wiki/>. Hardware behaviour.
- **Public Crystalis disassemblies** — linked, never vendored, and no bytes from
  either are reproduced here:
  [`crystalis-randomizer/crystalis-disasm`](https://github.com/crystalis-randomizer/crystalis-disasm)
  (hand-annotated; layout/geometry authority) and
  [`crystalisdisassembly/crystalisdisassembly`](https://github.com/crystalisdisassembly/crystalisdisassembly)
  (CDL-generated, real operand bytes in the fixed bank; instruction-semantics
  authority). The widescreen feature's location format, true camera and
  decode design ([`docs/research.md` §23](docs/research.md)) were read from
  these two; the margin-sprite emission map (`DrawMetasprite` at CPU `$8268`,
  bank `$0E`) likewise. Facts and addresses only — every measurement in
  `docs/research.md` was re-derived against this project's own ROM and build.

## Legal and project notices

### Not affiliated with the rights holders

Crystalis was developed by **Compile** (now Compile Heart) and originally
published by **SNK** in 1989; the North American release was published by SNK of
America. The ROM this project targets is the one included in **SNK's 40th
Anniversary Collection**, a re-release of that original carrying no modifications
of its own.

This project is not affiliated with, endorsed by, sponsored by, or approved by
Compile, Compile Heart, SNK, Nintendo, or any other company holding rights in the
game, nor by any of their parents, subsidiaries, affiliates, successors or
assignees. It is an independent non-commercial fan project. *Crystalis* and all
related material are the property of their respective rights holders. Trade,
brand and product names are used only to identify the hardware and software
recompiled here and to credit the tools it builds on, and remain the property of
their respective owners. *Crystalis* is a trademark of its respective owner.

This repository contains no Crystalis ROM and no assets extracted from one; you
must supply your own legally obtained copy.

### AI disclosure

This project was developed with the assistance of AI coding agents, which were
used for the project scaffolding, the build and setup scripts, the configuration,
and substantial parts of the documentation. The human maintainer directs the work,
reviews the output, decides what ships, and is responsible for the contents of
this repository.

The upstream projects this builds on — NESRecomp, recomp-ui, MesenCE and the
RetroPortingToolKit documentation — are not covered by this statement. Each
carries its own authorship, its own licensing and its own account of how it was
built, published by its own authors; the attribution is recorded in
[`NOTICE.md`](NOTICE.md).

### No game content

No ROM, no extracted assets. The licence in this repository covers the source
code here and grants no rights to the game itself. What a build produces is a
statically recompiled build of the original 6502 code, which is inherent to
static recompilation. **No prebuilt binary is distributed here** — the generated
C, the built executable and the build directory are all gitignored.

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md), with attribution in
[`NOTICE.md`](NOTICE.md). The submodules carry their own licences.