# Crystalis Recompilation

<p align="center">
  <img src="Screenshot_2026-12-09_16-34-23.png" alt="Crystalis gameplay in widescreen, recompiled build" width="640">
  <br>
  <img src="https://img.shields.io/github/license/saftle/Crystalis-Recomp?color=brightgreen" alt="License: PolyForm Noncommercial">
  <img src="https://img.shields.io/badge/status-playable-success" alt="Status: Playable">
  <img src="https://img.shields.io/badge/linux-lightgrey" alt="Linux">
</p>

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
| **Runs** | boots, plays the intro, reaches the `CRYSTALIS` title screen and its `START / CONTINUE` menu by frame 2500; complete routes through dungeon, town, shop, save, death and restart |
| **Timing** | ~29,780 cycles/frame against an NTSC model value of 29,780.5 |
| **Verified against** | MesenCE 2.2.1 — a 60-frame boot (CIRAM and OAM byte-exact) **and** two played sessions (2,895 and 14,434 frames; picture median 15 px over 1,085 gameplay frames). Byte state diverges progressively in both — every class understood, none visible. See [Verification](#verification) |
| **Mods** | seven, all off by default — an overscan crop (248×222) and widescreen (16:9 / 21:9 / 32:9) with the map in the side margins, decoded from ROM ahead of the camera, which are mutually exclusive; plus CRT/composite and pixel-art upscaler filters and a sprite-limit removal that compose with either, a PPU-overclock timing change, and an experimental diorama view |
| **Engine patches** | four — `001-frame-state-capture`, an opt-in copy of the frame's own nametables/palette/CHR window (the live accessors return the *next* frame's state at a frame boundary); `002-game-default-audio-synthesis`, which lets this title declare band-limited audio as its default below the player's saved choice; `003-controller-clock-during-extra-scanlines`, which keeps the pad clocked while a PPU overclock's added lines freeze the audio clock; and `004-menu-item-capacity`, which raises the runtime menu's row array so a per-entry cheat menu cannot silently crowd out Quit/Save states. All strictly additive and upstreamable as-is; see [`patches/active-patches.md`](patches/active-patches.md) |
| **Open bugs** | none known in gameplay — caveats are the verification bound above and plan items 6b/8 (an engine accessor bug that does not affect the shipped features, and the unmeasured anchor horizon) |

Built with [NESRecomp](https://github.com/mstan/nesrecomp) by Matthew Stanley.
Framework questions belong upstream; game-specific issues belong here.
**This port is in active development; expect rough edges.**

> **Fan project.** Unaffiliated with and not endorsed by any rights holder — see
> [Legal and project notices](#legal-and-project-notices). No game content is
> included; you supply your own legally obtained ROM. Built with substantial AI
> assistance — see the [AI disclosure](#ai-disclosure).

## Table of Contents

- [Features](#features)
- [Releases](#releases)
- [Quick start](#quick-start)
- [What this recomp adds](#what-this-recomp-adds)
  - [Overscan crop](#overscan-crop)
  - [Widescreen](#widescreen)
  - [Recording a playthrough](#recording-a-playthrough)
- [Controls](#controls)
- [What is and is not finished](#what-is-and-is-not-finished)
- [How it works](#how-it-works)
- [Headless and scripted runs](#headless-and-scripted-runs)
- [Verification](#verification)
- [Recording, in detail](#recording-in-detail)
- [ROM specifications](#rom-specifications)
- [References](#references)
- [Legal and project notices](#legal-and-project-notices)
- [License](#license)

---

# Playing

## Releases

Prebuilt binaries are published on the
[releases page](https://github.com/saftle/Crystalis-Recomp/releases):

| File pattern | What it needs |
|---|---|
| `crystalis-recomp-1.0.0-*.AppImage` | nothing — one file: `chmod +x` it and run it |
| `crystalis-recomp-1.0.0-*.tar.gz` | SDL2 and OpenGL |
| `crystalis-recomp-1.0.0-*.zip` | nothing — unpack and run `CrystalisRecomp.exe` |
| `crystalis-recomp-1.0.0-*.flatpak` | the Freedesktop 26.08 runtime (e.g. from Flathub) |

**No ROM is included, and none is needed to install.** Start the game and the
launcher asks for your own copy, then verifies it against the cartridge
identity compiled into the binary.

Where the launcher keeps its settings depends on how you installed it:

| Install | Settings, mod state and the picked ROM path |
|---|---|
| Tarball / Windows ZIP | next to the executable, in the folder you unpacked it into |
| AppImage | in a `.crystalis-recomp` folder next to the `.AppImage` (the writable copy the launcher runs from) |
| Flatpak | `~/.var/app/org.saftle.CrystalisRecomp/data/crystalis-recomp/` |

Two things worth knowing about the packaged builds:

- **The AppImage writes its settings next to itself**, in a
  `.crystalis-recomp` folder holding the writable copy it runs from.
  Delete that folder to reset the launcher to its defaults.
- **The launcher shows project-original box art**, drawn for this port by
  `tools/release/make_boxart.py` from a screenshot of this build. Replace
  `assets/img/boxart.tga` with a 24-bit TGA of your own to change it. The
  retail cover is not shipped: it carries the Nintendo Seal of Quality and
  the line *"Licensed by Nintendo for Play on The Nintendo Entertainment
  System"*, and this program is neither licensed nor endorsed by Nintendo.
  (Releases are built by hand on the maintainer's machine — see
  `tools/release/README.md` — because the build recompiles your ROM copy;
  it never leaves that machine.)

Building it yourself instead? [Quick start](#quick-start) below.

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
  [Verification](#verification) · **[AGENTS.md](AGENTS.md)**, which is the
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

## Features

All enhancements below are **optional and off by default**. With everything
off, the build is byte-identical to the unmodded game.

| Feature | What it does |
|---|---|
| **Overscan crop** | Presents the game's own 248×222 rectangle (left 8, top 4, right 0, bottom 14) instead of all 256×240 |
| **Widescreen** | 16:9 / 21:9 / 32:9 (394 / 518 / 790) — margins show the decoded location at the absolute camera, ahead included, plus margin sprites the game culled |
| **Playthrough recorder** | `tools/play_record.sh` records what the guest read, plus a save state pinning the machine (RNG included) |
| **Scroll diagnostic** | `CRYS_TRACE=1/2/3` — scroll summary / per-frame CSV / per-scanline, the measurements behind the world-extent answer |
| **Audio** | Band-limited synthesis by default (the title declares it; a saved `[Audio] Synthesis` choice in the launcher always wins). `CRYS_AUDIO_SYNTH=legacy` keeps the box-average A/B path. Guest state identical either way, measured |
| **CRT / Composite** | JVC-style phosphor mask, composite bleed, halation and bloom over the presented picture (3× alone, 1:1 over the upscaler). Presentation only |
| **Upscaler** | EPX (3×), MMPX (2×) or xBR level 2/3 (2×–4×) pixel-art scaling of the presented picture. Presentation only; set the window scale to 1 (the scaler *is* the scale) |
| **PPU overclocking** | Extra blank scanlines before the NMI (0–262), giving the guest more CPU time per frame. Deliberately changes console timing — off by default, not hardware-accurate; measured on this cart, the story intro runs ~40 frames ahead at 262 lines |
| **Cheats** | RetroArch `.cht` files (132 entries shipped, all off — one in-game menu row each): freezes, conditional writes, Game Genie / Pro Action Replay spellings. This one writes guest RAM on purpose; off is byte-identical to stock |
| **Replays** | Record a session to a self-contained `.crysdemo` (anchor save state + input schedule + mod config) and replay it later from the same point: in-game menu, `--demo-record/--demo-play/--demo-list`, or TCP `demo` commands |
| **Remove sprite limit** | Draws every OAM sprite with no 8-per-scanline hardware limit (91 frames of the recorded route exceed it). Presentation only. The game's own OAM-cursor wrap (29 saturated frames) is not recovered — those parts never reach OAM |
| **Diorama (experimental)** | The playfield as a tilted-floor 2.5D scene through the engine's voxel renderer; the status bar stays flat. Highly experimental, flat floor only |

## What this recomp adds

Six mods in the launcher's **Mods** screen are display features, all
**off by default**.
The crop and widescreen are mutually exclusive display modes; the CRT
filter and the upscaler compose with either (and each other), running as
the last stage of the present chain over whatever picture they present,
sprite-limit removal redraws that picture's sprites with no scanline
cap, and the diorama re-presents the playfield as a tilted scene.
None of the six touches guest state: `--frame-log` is byte-identical
with any of them on. A seventh mod, PPU overclocking, is
different: it deliberately changes console timing (below). With
everything off, the build is the unmodded game.

### Picture filters (CRT + upscaler)

*Mods screen → Display (`crystalis.crt`; `crystalis.upscaler`)*

The presented picture — stock, cropped, or widescreen — through a
CRT/composite filter (JVC-style phosphor mask, composite bleed, halation,
bloom) and/or a pixel-art upscaler (EPX 3×, MMPX 2×, or xBR level 2/3 at
2×–4×; EPX and MMPX never invent a colour, xBR blends along edges). Alone,
the CRT filter scales the picture 3×; combined with the upscaler it masks
the scaled picture 1:1, so the picture grows by the scaler's factor only.
Both change the picture's size: set the window scale to 1 (the filter
*is* the scale). Headless: `--crt 1`, `--upscaler epx|mmpx|xbr2|xbr3`,
`--upscaler-scale 2|3|4`. Costs at 3× are real (the CRT filter is the
expensive one, tens of ms a frame on a wide canvas — the sister project's
measured table is in its research §38); the frame-log gate above holds
regardless.

### Remove sprite limit

*Mods screen → Display (`crystalis.remove-sprite-limit`, `--remove-sprite-limit`)*

The NES draws at most 8 sprites per scanline; past that the PPU drops
the rest. This cart exceeds the limit on 91 frames of the recorded
playthrough (peak 19 on a line, research §8), and the dropped sprites
flicker as the camera moves them across it. This feature redraws the
presented picture from the machine's sprite-free background capture
plus every live OAM sprite, in OAM priority order and with no
scanline limit — the same list the PPU drew from, minus its cap. The
guest is untouched (`--frame-log` byte-identical with it on), and it
composes with the crop and widescreen like the picture filters do.

The honest limit: DrawMetasprite's own cursor wraps past slot 63 on
29 frames, and parts after the wrap were never computed into OAM —
those cannot be recovered from OAM and are **not** claimed here
(measured; see `docs/verification.md`). Recovering them would need
the sister project's cursor-pinning capture, whose presented-list
model does not fit this game's per-frame OAM rebuild: measured
directly, it ghosts sprites the game has since hidden.

### Diorama (experimental)

*Mods screen → Display (`crystalis.diorama`, `--diorama 1`, pitch option)*

> **Highly experimental — not recommended for normal play.** A proof of
> concept ported from the sister project's diorama: the playfield
> (rows 0–191) tilts like a tabletop model through the engine's voxel
> renderer, sprites stand as cards on it, and the status bar below
> stays flat and pixel-identical (measured over the whole recorded
> route). The floor is flat (no relief), objects the game culled have
> no card, and title/story screens are not excluded at v0 (no clean
> discriminator measured — see `docs/verification.md`). Presentation
> only: `--frame-log` byte-identical with it on.

### PPU overclocking

*Mods screen → Emulation (`crystalis.ppu-overclock`, `--ppu-overclock N`)*

Extra blank scanlines before the NMI (0–262), so the guest gets more CPU
time per frame — the same mechanism as MesenCE's "additional scanlines
before NMI". Nothing new is drawn (the lines are blank, audio is paused
across them) and the picture stays 256×240. **This deliberately changes
console timing and is not hardware-accurate** — off by default, and the
~29,780 cycles/frame invariant does not apply while it is on (262 lines
doubles it). Measured on this cart (`crys_playthrough`, 2026-12-10): the
story intro runs ~40 frames ahead by f1250, gameplay frames are mostly
picture-identical at the same frame, and the title still leaves on the
scripted START — no spurious input (patch 003 keeps the pad clocked
inside the added window).

### Replays

*In-game menu → Replays → Browse Replays, or `--demo-record` / `--demo-play`
/ `--demo-list`, or the TCP `demo` command*

Record a play session to a self-contained `.crysdemo` file — the machine
state at recording start (the RNG anchor), the input schedule, the mod
configuration and metadata — and replay it later from the same point
with the same inputs. Pause/resume/stop-watching are menu rows and TCP
commands (`demo_pause` etc.) alongside start/stop/load/browse.

This does not replace `tools/play_record.sh`: that captures per-frame
screenshots, the `CRYS_TRACE` log and two anchor+probe save states for
the measurement tools, while a `.crysdemo` captures only inputs and one
state — enough to *watch* a session again identically (measured:
replaying a recorded playthrough reproduces its `--hash-out` byte for
byte), not enough to analyse it.

### Cheats

*In-game menu → Cheats (`cheats/Crystalis (USA, Europe).cht`, beside the
executable; `--cheat CODE`, `--cheats FILE`, `--no-cheats`)*

RetroArch `.cht` cheats: every code in the file is a row in the in-game
Cheats menu, all off to begin with, holding RAM freezes, conditional
writes (`AAAA?CC:VV`), and Game Genie / Pro Action Replay spellings —
plus codes written for any libretro NES core, which load unchanged. The
132 shipped entries come from libretro-database and are **unverified**
(that project calls its files auto-generated; several are duplicates at
different values — see `cheats/README.md` for provenance). Turning a
freeze off puts back the byte the machine held when the cheat first
wrote it.

**This one is not hardware-accurate, and it changes the game.** An armed
cheat writes the machine's RAM (or substitutes a byte the CPU reads out
of PRG ROM), so a save state or vector made with one armed does not
compare against a stock one. That is why nothing is armed by default:
every row ships off, and with everything off the build is
byte-identical to stock (measured). A Game Genie code here changes the
constants the game compares against and the data it reads — it cannot
retarget an instruction, because opcodes are already `goto` in the
recompiled code (`cheats/README.md` has the long version).

### Overscan crop

*Mods screen → Display (`crystalis.overscan-crop`, feature `crop-overscan`)*

Presents the game's own **248×222** rectangle instead of all 256×240 — what an
emulator's overscan removal does. The rectangle is asymmetric because the
right margin does not exist: the game's status-bar box closes on the last
column (left 8, top 4, right 0, bottom 14, measured off the box the game
draws inside — not off a generic symmetric setting, which removes 57.4%
drawn art here). No options: the rectangle is a property of the cartridge.
`--crop game|L:T:R:B|off` overrides it headlessly.

### Widescreen

*Mods screen → Display (`crystalis.widescreen`, feature `widescreen`)*

Presents **16:9 / 21:9 / 32:9** (394 / 518 / 790 columns, computed from the
cropped 222 rows) with more of the map in the side margins. A location is a
grid of 256×240 screens wider/taller than one screen; the host decodes the
current location from ROM (metatile screens through the tileset tables, with
the game's flag-alternative substitution) and renders it at the camera's
absolute position — **ahead of the camera included**. Outside the location
rectangle is solid black: the clip is the fallback, and 1×1 locations need
no special case. Margin sprites are captured read-only before the game's
own cull (and synthesised for objects never yet emitted), so actors remain
whole across the seams.

Options: `aspect` (`stock` = crop only, `16:9`, `21:9`, `32:9`) and
`redraw_edges` (on by default: repaint the flickering entering-edge columns
from the decode). The centre of a wide frame is pixel-for-pixel the
unmodded game in steady state; during pans it differs only in
gate-flagged streamer-late columns. Headless override: `CRYS_WIDE`,
`CRYS_REDRAW_EDGES`.

**The honest limits.** Outside the location rectangle the margin is solid
black — at 21:9/32:9 in a small location that is most of the margin, and it
is deliberate: padding-screen art there would be invented picture.
Extended-flag (shop) locations and the Dyna screen are declined outright.
Margin art renders from the build-time CHR cache, so CHR-cycled animation
(water, torches) holds the phase captured at decode time in the margins
while the centre stays live. During pans the centre differs from stock
only in gate-flagged streamer-late columns; in steady state it is
pixel-identical (0 differing pixels over 300 stationary frames, measured).

**What it costs: nothing.** Presentation only, and proven: frame log
byte-identical feature on/off (hooks included), centre pixel-exact vs the
stock crop at checked frames, gate 846/846 ok on settled town frames
(typical 8/768 bad cells). Measurements and the thirteen live-capture
corrections behind them: [`docs/widescreen.md`](docs/widescreen.md) §23.8.

This was answered wrongly three times here before the game's own writes
and the public disassemblies settled it — the rule that catches all three
is in [`docs/widescreen.md`](docs/widescreen.md): *a camera or scroll
range is a statement about the window, never about the map.*

### Recording a playthrough

`tools/play_record.sh <name>` plays in a window and records what the guest
actually read (`--record-input`), plus a save state so the capture pins the
machine (RNG included) and a replay can be *checked*, not hoped to match.
Mod selection is generated per run (`CRYS_MODS`; unset = stock). See
[Recording a playthrough](#recording-a-playthrough).

## What is and is not finished

**Works:** boot, intro, title menu, naming, dungeon, overworld, town, shop,
save, death and restart — all reached by recorded playthroughs and compared
against MesenCE frame by frame.

**Not done, in order of how much it matters:**

- **Byte state is not byte-exact over long sessions.** The picture agrees
  (median 15 px over 1,085 gameplay frames; shop/equipment identical), but
  byte state diverges progressively from ~frame 215 — every class a counter
  sampled a fraction of a cycle apart, amplified by sprite bookkeeping at
  ~1980, none of it visible. On a game this timing-sensitive (a one-frame
  input delay is visible from frame 320 in MesenCE against itself) no two
  independent implementations would be byte-exact over thousands of frames.
  "Renders correctly" is supported; "state is byte-exact" is not
  ([`docs/research.md` §6.5](docs/research.md)).
- **A third co-simulated route** (boss, ending) has not been run; the seed
  file does not cover those areas yet (plan item 0). Third-party TASes do
  not replay here (different ROM dump + power-on RAM neither side can
  express; research §11–§12) — deferred, deliberately.
- **100% native coverage is a hookability result, not speed.** Seeds took
  execution from 5.9% to 100% native for 4.9% (the LLE PPU is the
  bottleneck). What they buy is that a `[[mod_function_hook]]` site only
  exists in recompiled code — at 5.9% no mod could be written at all.
  Seeding from a boot is not enough: boot-only roots and a playthrough's
  overlapped by exactly one address (research §3).

---

# How it works

<details>
<summary><b>Developer docs — how it works (click to expand)</b></summary>

## Developer docs

**[AGENTS.md](AGENTS.md)** — the operating manual for coding agents: rules,
commands, hard constraints, and pointers. Start here before touching anything.

**[docs/research.md](docs/research.md)** — the measurement record (§1–§19):
ROM specs and the header-bit trap, first run, native coverage, display mods,
co-simulation, played sessions, battery saves, sprites, the MMC3 IRQ split,
`--ram-init` dependence, published TASes, save-state anchors, and the town
walks that settled the world-extent question.

**[docs/widescreen.md](docs/widescreen.md)** — the widescreen record: the
shipped §23 decode design and verification, preceded by the superseded
strip/count design (§20), design history (§21), and the RCRness model (§22).

**[docs/plan.md](docs/plan.md)** — open items only, with what would close
each. **[docs/verification.md](docs/verification.md)** — the gate manual.
**[docs/known-issues.md](docs/known-issues.md)** — pitfalls.
**[docs/mesen-lua-api.md](docs/mesen-lua-api.md)** — oracle Lua reference.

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
decisions rather than by watching pixels go by. Widescreen reads placements
the game computed and discarded (off-screen sprites), the same principle.

The cost is that recompilation is one-way. The toolchain goes ROM → C and there is
no C → ROM path. Which is also why this repository contains **no ROM and no assets
extracted from one** — addresses, sizes and hashes are facts about a cartridge and
are fine; bulk game bytes are not.

## Repository layout

| Path | |
|---|---|
| [`src/game.toml`](src/game.toml) | Recompiler config: window title, seed-file wiring, three margin-sprite hook sites, and a comment recording why every other key is absent |
| `CMakeLists.txt` | The game project. Wraps the engine's own project file and adds what that file cannot express, which is why the submodule needs no edits |
| `external/nesrecomp/` | Pinned engine submodule — tracks pristine `origin/master`, with two strictly additive patches applied on top |
| `external/recomp-ui/` | Pinned launcher and in-game menu |
| `external/mesence/` | MesenCE, the reference emulator. Fetched at setup, gitignored |
| `roms/` | Your ROM goes here (gitignored) |
| `docs/` | [`README.md`](docs/README.md) (index), [`research.md`](docs/research.md) (measurements §1–§19), [`widescreen.md`](docs/widescreen.md) (§§20–23), [`plan.md`](docs/plan.md) (open items), [`verification.md`](docs/verification.md) (gates), [`known-issues.md`](docs/known-issues.md) (pitfalls), [`mesen-lua-api.md`](docs/mesen-lua-api.md) (oracle API) |
| [`src/crys_host_extras.c`](src/crys_host_extras.c) | Game-specific host code — the overscan crop, the playthrough recorder, the `CRYS_TRACE` scroll diagnostic (summary / per frame / per scanline), widescreen activation, and the activation wiring for the other features below |
| [`src/crys_ws.c`](src/crys_ws.c) · [`src/crys_ws.h`](src/crys_ws.h) | The widescreen feature itself — the per-location ROM decode, the absolute camera snapshot, the seam gate, margin-sprite capture/synthesis |
| [`src/crys_display.c`](src/crys_display.c) (+ `crys_crt_filter.c`, `crys_epx.c`, `crys_mmpx.c`, `crys_xbr.c`) | The picture filters — CRT/composite and the pixel-art upscaler, the last present stage over crop/widescreen output |
| [`src/crys_flicker.c`](src/crys_flicker.c) | Remove-sprite-limit — every live OAM sprite redrawn over the background capture, no 8-per-scanline cap |
| [`src/crys_diorama.c`](src/crys_diorama.c) | The diorama (2.5D) view — the playfield as a tilted-floor scene through the engine voxel renderer; status band restored after |
| [`src/crys_cheats.c`](src/crys_cheats.c) | The cheat engine (RetroArch `.cht`) — the one unit that writes guest RAM, kept separate so that boundary is visible in the tree |
| [`src/crys_demo.c`](src/crys_demo.c) · [`src/crys_demo_ui.cpp`](src/crys_demo_ui.cpp) | Demo capture/replay (`.crysdemo` archives) and its in-game replay browser overlay |
| [`src/crys_recon.c`](src/crys_recon.c) · [`src/crys_recon.h`](src/crys_recon.h) | The playfield rebuilt from the frame's own state — retained as a diagnostic (the shipped margins decode the location from ROM instead) |
| [`src/cycle_seeds.txt`](src/cycle_seeds.txt) | 10,307 discovery roots (21 banks) merged from a boot and two playthroughs |
| `mods/packages/` | Seven packages, all off by default: `crystalis.overscan-crop` (the game's own 248×222 rectangle, measured) and `crystalis.widescreen` (16:9 / 21:9 / 32:9, with the map in the margins), mutually exclusive; plus `crystalis.crt` and `crystalis.upscaler` picture filters, `crystalis.remove-sprite-limit` and `crystalis.diorama`, which compose with either, and `crystalis.ppu-overclock` |
| [`tools/play_record.sh`](tools/play_record.sh) | Plays the game in a window and records the session as a replayable vector **plus a save state**, so the capture pins the machine and a replay can be checked. Mod selection is generated per run (`CRYS_MODS=`, empty = stock) instead of inherited from the last session |
| [`tools/state/`](tools/state/) | Takes that save state out of a running window, and compares a replay against it |
| `tools/tas/` | The co-simulation harness — `run_tas.py`, `diff_tas.py`, `cycframe.py`, the vector converters |
| `tools/frame_gen/` | MesenCE frame export and the oracle Lua probes |
| `tools/compare_frames.py` | Palette-index frame comparison (informational only) |
| `venv/` | The interpreter for everything in `tools/` — Pillow + numpy |
| `tas/vectors/` | Recorded input vectors — including `crys_playthrough.input` (2,895f) and `crys_playthrough2.input` (14,434f), the sessions the co-simulation results are reproducible from |
| `build-cycle/` | The build. Gitignored; holds the per-instruction generated C and `nes_game` |

### Project tree

```
Crystalis Recomp/
├── roms/                          # your ROM goes here (gitignored)
├── src/
│   ├── game.toml                  # recompiler config: title, seeds, sprite hook sites
│   ├── cycle_seeds.txt            # 10,307 discovery roots (100% native)
│   ├── crys_host_extras.c         # crop, recorder, trace, feature wiring
│   ├── crys_ws.c · .h             # widescreen: ROM decode, gate, margin sprites
│   ├── crys_display.c (+ filters) # CRT + pixel-art upscaler present stage
│   ├── crys_flicker.c             # remove sprite limit (live-OAM redraw)
│   ├── crys_diorama.c             # diorama 2.5D view (experimental)
│   ├── crys_cheats.c              # .cht cheat engine (writes guest RAM)
│   ├── crys_demo.c · crys_demo_ui.cpp # demo capture/replay + browser
│   └── crys_recon.c · .h          # frame-capture playfield rebuild (diagnostic)
├── external/
│   ├── nesrecomp/                 # engine (pinned submodule, four patches on top)
│   ├── recomp-ui/                 # launcher + in-game menu (pinned submodule)
│   └── mesence/                   # MesenCE oracle (gitignored, fetched at setup)
├── mods/packages/                  # crop + widescreen (exclusive) + crt/upscaler/sprite-limit/diorama/ppu-overclock
├── cheats/                         # the shipped .cht cheat file (copied beside nes_game)
├── tools/
│   ├── play_record.sh             # play in a window, record the session
│   ├── state/                     # save-state anchors: pin the machine, not just the inputs
│   ├── tas/ · frame_gen/          # co-simulation harness + MesenCE probes
│   └── ws_*.py                    # widescreen/present diagnostics
├── tas/vectors/                   # recorded input vectors
├── build-cycle/                   # the build (gitignored)
├── patches/                       # engine patches — four active, one archived
├── docs/                          # index, research, widescreen, plan, verification, known-issues, mesen-lua-api
├── setup.sh · build_and_run.sh · CMakeLists.txt
├── AGENTS.md                      # operating manual for coding agents
└── README.md
```

## The three files that matter

**`src/game.toml`** carries the window title, the `cycle_seed_file`, and the
three margin-sprite hook sites — keyed by `length` + `crc32`, never by
`bytes`, so no ROM data is committed, and declaring no `id` so they bind by
address. The subtle part: **a hook site only exists in recompiled code.**
At the unseeded 5.9% native share a hook compiles, binds, reports a
callback count, and never fires. `src/cycle_seeds.txt` (10,307 roots from a
boot + two playthroughs) is what makes the hooked code native — and
seeded/unseeded frame logs are byte-identical, so the guest cannot tell.

**`src/crys_ws.c`** is the widescreen feature: per-location ROM decode,
latch snapshot (`$07D8`, never the working copy), seam gate, and the
margin-sprite capture/synthesis. It reads ROM/RAM and writes nothing to
the guest; its isolated scopes restore the machine bit-for-bit.

**`src/crys_host_extras.c`** is the host side: crop presentation, the
`--record-input` recorder, the `CRYS_TRACE` diagnostic, widescreen
activation, and the activation wiring for everything else. The other
feature units follow the same boundary: `src/crys_display.c` (picture
filters), `src/crys_flicker.c` (sprite-limit redraw) and
`src/crys_diorama.c` (2.5D view) present only and write no guest state;
`src/crys_demo.c` records and replays guest state without writing it.
The one deliberate exception is `src/crys_cheats.c`, kept separate
precisely because it writes guest RAM — with every row off (the shipped
default) it is byte-identical to stock, which is the form its gate
takes. That boundary — presentation reads the machine, only cheats
write it, and only when a player arms them — is the property the whole
design is built around, and the frame-log proofs above exist to keep
it true.

**`mods/packages/*/*/manifest.toml`** are declarations, not code. A
`.nesmod` archive may not carry native code, so each package names a
feature whose implementation is statically linked into `nes_game` and
selected by a stable id — which is also why a package cannot carry a
different licence from the code it points at (see [`NOTICE.md`](NOTICE.md)).

## Headless and scripted runs

```bash
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" [flags]
```

| Flag | |
|---|---|
| `--frames N` `--input FILE` `--screenshot PATH` | imply headless |
| `--ram-init zeros` | **pass this on every comparison run.** Pattern RAM otherwise, and two runs are not comparable |
| `--shot-every N --screenshot PATH` | the machine's native 256×240 frame — **always 256×240, even with the overscan crop on**, because this is the co-simulation path |
| `--present-out PATH --present-every N` | writes what the **window** would show, crop and margins included — the only path that can exercise a presentation mod |
| `--crop WHAT` | `L:T:R:B` pixels, `game` for this cartridge's rectangle, or `off`; overrides the mod selection |
| `--mods-root DIR` | the mod catalog. **A headless run reads no mods without it**, so a feature enabled in `state.toml` silently stays off |
| `--crt 0\|1` `--upscaler KIND` `--upscaler-scale N` `--remove-sprite-limit` `--diorama 0\|1` | the picture/presentation features, from the command line (they override the saved catalog selection; `--present-out` is the path that shows them) |
| `--ppu-overclock N` | extra blank scanlines before the NMI, 0–262 — deliberately changes console timing, so cycles/frame is ~2× at 262 |
| `--cheat CODE` `--cheats FILE` `--no-cheats` | arm libretro cheat code(s) now / load a `.cht` file / drop every loaded cheat (restoring frozen RAM bytes) |
| `--demo-record NAME` `--demo-play FILE` `--demo-list` | record a `.crysdemo` capture from power-on / replay one / list captures and exit (pass a headless flag like `--frames 1` for the listing path) |
| `--frame-log-at mesen --frame-log FILE` | per-frame state snapshots (RAM, CIRAM, palette, OAM, picture indices) for co-simulation |
| `--mem-frame N --mem-out FILE` | memory dump at a frame |
| `--miss-log FILE` | lists ROM addresses that ran on the interpreter, as `4k:<bank>:<addr> <count>` — the input to `src/cycle_seeds.txt` |
| `--frame-shift N` | `diff_tas.py` only: pin the **state** alignment instead of measuring it |
| `--pic-tol N` | `diff_tas.py` only: the per-channel RGB tolerance for the picture layer (default 64) |
| `--record-input FILE` | records the played session to FILE as a replayable `--input` vector |
| `--load-state FILE` | start from a save state and **continue at the frame it carries**, so `--frames` stays the total |
| `--save-state N:FILE` | write one **after** frame N ran — header records N+1 |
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

A worked widescreen run — every frame presented (the compositor only runs
when something presents), wide aspect explicit (headless `fit` would
resolve to stock 256 and never call the compositor):

```bash
CRYS_WIDE=21:9 CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 900 --input tas/vectors/crys_playthrough.input --ram-init zeros \
  --mods-root build-cycle/mods \
  --present-out tmp/wide/on_%05d.png --present-every 1
```

Two gotchas that cost time here:

- **`--screenshot` writes the literal path *and* an indexed variant** when the
  path contains no `%` directive. Use an explicit `%05d` pattern.
- **`--present-every N` is a present interval, not a screenshot density knob.**
  Every "drawn"/"composed" figure is a stride-1 figure; a figure taken at
  another stride is meaningless.

## Verification

Three layers, all comparing state rather than pixels (full manual:
[`docs/verification.md`](docs/verification.md)):

- **Co-simulation vs MesenCE** — 60-frame boot byte-exact (CIRAM/OAM), plus
  two played sessions agreeing on the picture (median 15 px / 1,085 frames)
  while byte state diverges understoodly from ~f215. The two sides label
  frames one apart and picture/state need different shifts; `diff_tas.py`
  measures both every run.
- **Presentation proofs** — every presentation mod's frame log is
  byte-identical on/off (crop, widescreen, picture filters,
  sprite-limit removal, diorama; cheats likewise with every row off);
  the centre is pixel-exact in steady state; per-mod gates are in
  [`docs/verification.md`](docs/verification.md). The PPU overclock is
  the one feature that changes timing by design.
- **Seed identity** — seeded vs unseeded frame logs byte-identical
  (8,129,532 B / 60f and 392 MB / 2,895f). Re-run after any seed change.

**Ask before running blargg or the full TAS harness** — minutes of compute,
and blargg gates the shared engine, not this game.

## Recording, in detail

The title screen is on an attract timer (~2250–2505; input outside it is
ignored, not queued), so hand-written vectors miss silently. Record instead:

```bash
tools/play_record.sh <name>        # runs until you close the window
```

Close the window normally (never SIGKILL — the frame-count trailer is
written from the destructor). The capture writes `repro.input` (what the
guest read), `trace.log`, screenshots, a private mod catalog, and save
states (`state.bin`, optionally `probe.bin`) via `tools/state/`. Measured
route from power-on: START at f2400 leaves the title; intro ~3100; naming
keyboard ~5400, skipped with START.

| Knob | What it does |
|---|---|
| `CRYS_MODS` | which mods are on — a comma/space list of feature ids (`crop-overscan`, `widescreen`, `crt`, `upscaler`, `ppu-overclock`, `remove-sprite-limit`, `diorama`); unset/empty = stock. Generated into `state.toml` per run, never inherited. Options beyond widescreen's aspect/redraw-edges use their manifest defaults in captures |
| `CRYS_ASPECT` | widescreen aspect (`16:9` default in this script; the launcher default is also 16:9) |
| `CRYS_REDRAW_EDGES` | `on`\|`off` — repaint entering-edge columns from the decode (default on) |
| `CRYS_ANCHOR` | frame to write `state.bin` at (default 2400; `0` disables) |
| `CRYS_ANCHOR_PROBE` | frames later for `probe.bin`, so the anchor is *checked* (off by default: states can't be taken closer than ~6 frames apart) |
| `CRYS_VECTOR` | replay a recorded vector **through the window**, unattended |
| `CRYS_EXTRA` | extra flags, appended to every printed replay command; refuses `--ram-init` |
| `CRYS_TRACE` | `1` summary / `2` per-frame CSV / `3` per-scanline (default 1 via this script) |

Two traps worth knowing before you read a capture: a headless replay of a
windowed capture is **not guaranteed** to be the same machine (analyse the
capture where it was made; the anchored replay is the measured exception,
research §16), and the frame you ask the anchor for is not the frame you
get (3–5 late; `anchor.json` holds the server-reported frame).

</details>

---

# Notes from the trenches

*Recorded because each of these has already cost time in this project, which
means the next person will otherwise pay it again. Full list:
[`docs/known-issues.md`](docs/known-issues.md).*

- **Pass `-DSDL2_DIR` and `-DNESRECOMP_RECOMP_UI` explicitly.** The engine
  vendors Windows-only SDL2, and its auto-detect looks in the wrong place —
  miss either and the build *succeeds* wrongly (link failure, or a window
  with no launcher). Both scripts pass them; load-bearing, not tidiness.
- **A build that falls back to default config is the worst failure mode
  here.** A malformed `game.toml` is parsed, ignored, and the build still
  succeeds. Check the coverage line on every regen.
- **Header bits are not read the way they look.** `flags6 = 0x42`: bit 1 is
  the *battery* bit. Nametable arrangement is bit 0 alone — horizontal,
  confirmed by the ROM's single `STA $A000` at `$F2D3` (research §1).
  Never "fix" the header.
- **Prove the harness can see the effect first.** A negative result from a
  tool never tested against a known positive is not a negative result.
  Before trusting any comparison, make it fail on purpose.
- **A camera/scroll range is a statement about the window, never the map.**
  The one exception is a clamp read from the game's own code. Full
  procedure: `docs/known-issues.md`, `docs/widescreen.md`.
- **A gate that cannot pass cannot have been run, and a gate with nothing
  to compare must decline, not pass.** The strip-era seam gate once
  treated "no cells compared" as agreement; the shipped gate declines
  instead (research §20.9 in `docs/widescreen.md`). Check that a gate
  *ran* — a count printed, not silence — before believing green.
- **Play it.** Most widescreen defects here (thirteen corrections in
  `docs/widescreen.md` §23.8) were found by live windowed captures, not
  scripted vectors: a scripted run never reaches the states that break
  bookkeeping, and a headless replay of a windowed capture is a different
  machine besides. Record the session; analyse it where it was made.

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
| Payload CRC-32 | `BBE393DB` — the cartridge data after the 16-byte header, and the identity the mod packages target |
| Payload SHA-1 | `b96979921e09a1037a3de17d86f88a119d1a495a` |
| File SHA-1 | `48193a2b2e0a1473d3571a24b881140150dcd877` — the whole `.nes` file |
| File CRC-32 | `5027DE83` |
| File SHA-256 | `791e933744e7f5f2da6d46afe65f67b2afe289ad8dd65bebd057103e091628fc` |
| Payload SHA-256 | `0fc42aba8a424a8a0163c3ca5fb475cf00017662c5849205c9a42a73b8d8219c` |
| File size | 393,232 bytes (16-byte header + 393,216 data) |

## Developer docs

| | |
|---|---|
| [`AGENTS.md`](AGENTS.md) | The operating manual for coding agents: rules, invariants, known traps, verification discipline |
| [`docs/README.md`](docs/README.md) | Docs index — current vs historical |
| [`docs/research.md`](docs/research.md) | Measurements §1–§19, each with the command that produced it |
| [`docs/widescreen.md`](docs/widescreen.md) | Widescreen: shipped decode (§23) and superseded designs (§§20–22) |
| [`docs/plan.md`](docs/plan.md) | Open items only, with what would close each |
| [`docs/verification.md`](docs/verification.md) | Gate manual |
| [`docs/known-issues.md`](docs/known-issues.md) | Pitfalls and verified engine facts |
| [`patches/active-patches.md`](patches/active-patches.md) | Engine patches — two active, and the record of them |

## References

### Toolchain

- **[NESRecomp](https://github.com/mstan/nesrecomp)** — the recompiler and cycle
  backend this is built on; `runner/cyc/PROJECTS.md` is the integration contract.
- **[RetroPortingToolKit docs](https://github.com/RetroPortingToolKit/RetroPortingToolkit.com/tree/main/data/docs)** —
  house invariants, verification rituals, mod manifest format, agent guidance.
- **[recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui)** — the launcher
  and in-game menu.
- **[NESRecomp Discord (R.A.I.D.)](https://discord.gg/Ad9BwSzctP)** — community for
  AI-assisted retro recompilation.

### Other NESRecomp ports

- **[Super Mario Bros NES Recomp](https://github.com/mstan/SuperMarioBrosNESRecomp)** —
  its `docs/WIDESCREEN.md` reads enemy records in world coordinates out of game RAM;
  the model for rendering margin sprites from game state (our §21.14/§23 lineage).
- **[Zelda / Metroid NES Recomps](https://github.com/mstan/LegendOfZeldaNESRecomp)** —
  worked comparisons for HUD re-anchoring and off-screen retirement.

### Oracle, test ROMs and hardware

- **[MesenCE](https://github.com/nesdev-org/MesenCE)** — the reference emulator;
  every state claim in this repo is measured against it.
- **[NESdev Wiki](https://www.nesdev.org/wiki/)** — hardware behaviour (overscan,
  PPU fetching, MMC3 IRQs).

### This game

- **[crystalis-randomizer/crystalis-disasm](https://github.com/crystalis-randomizer/crystalis-disasm)** —
  hand-annotated; layout/geometry authority.
- **[crystalisdisassembly/crystalisdisassembly](https://github.com/crystalisdisassembly/crystalisdisassembly)** —
  CDL-generated, real operand bytes in the fixed bank; instruction-semantics authority.
  Linked, never vendored; no code or listings were lifted from either — both were
  consulted as reference only (see [`NOTICE.md`](NOTICE.md)), and no bytes from
  either are reproduced here. The widescreen
  location format, true camera, and decode design ([`docs/widescreen.md` §23](docs/widescreen.md))
  were read from these two, as was the margin-sprite emission map (`DrawMetasprite`
  at `$8268`, bank `$0E`) — facts and addresses only, every measurement re-derived
  against this project's own ROM and build.
- **[NJH-1001/RCRness](https://github.com/NJH-1001/RCRness) widescreen PR** — read as
  a model for world-cache architecture (engine half transfers completely; data half
  superseded by §23's plain-bytes format). [`docs/widescreen.md` §22](docs/widescreen.md).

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
their respective owners. *Crystalis* is a trademark of its respective owner. The
screenshot above is for identification and to demonstrate the project's output.

This repository contains no Crystalis ROM and no assets extracted from one; you
must supply your own legally obtained copy.

### Requests from rights holders

If you hold rights in anything covered here and want it taken down, open an
issue on the repository (or contact the maintainer directly through the
repository's own contacts). Verified requests from a rights holder are
honoured promptly: affected material is removed. This project exists because
someone loved a game; nothing about it is worth a fight with the people who
made it.

### AI disclosure

This project was developed with the assistance of AI coding agents, which were
used for the project scaffolding, the build and setup scripts, the configuration,
and substantial parts of the documentation. The human maintainer directs the work,
reviews the output, decides what ships, and is responsible for the contents of
this repository. The verification gates are not decoration: this project's
record is largely a record of instrumentation that reported success while
measuring nothing — the failure mode AI-assisted code invites, and the reason
every claim here is backed by a measurement rather than by reading the code.

The upstream projects this builds on — NESRecomp, recomp-ui, MesenCE and the
RetroPortingToolKit documentation — are not covered by this statement. Each
carries its own authorship, its own licensing and its own account of how it was
built, published by its own authors; the attribution is recorded in
[`NOTICE.md`](NOTICE.md).

### No game content

No ROM, no extracted assets — no tiles, CHR, nametables, palettes, audio, or
disassembly listings derived from the game's data. Addresses, sizes, hashes and
layout descriptions only, which are facts about the cartridge rather than the
game; the recompilation configuration keys its hooks by CRC32 rather than by
ROM bytes for exactly this reason. (The header screenshot is the one deliberate
exception: a presented frame, for identification — see above.) The licence in
this repository covers the source code here and grants no rights to the game
itself. What a build produces is a
statically recompiled build of the original 6502 code, which is inherent to
static recompilation. The generated C and the build directory are gitignored,
and no prebuilt binary is committed here — the [releases page](https://github.com/saftle/Crystalis-Recomp/releases)
carries the built ones (no ROM and no game assets in them: see
[Releases](#releases) above).

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md), with attribution in
[`NOTICE.md`](NOTICE.md). The submodules carry their own licences.

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp & recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
