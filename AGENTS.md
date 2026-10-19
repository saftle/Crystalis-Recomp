# Crystalis NES Recompilation

## Maintaining This File

- Everything here is a present-tense directive, constraint, or fact an agent needs *today*.
- Do NOT add changelog entries, "previously X, now Y" framing, or bug postmortems.
- When a bug is fixed, encode the lesson as a rule below, then delete the narrative.
- Keep entries concise. Prefer "Do X" / "Never do Y" over paragraphs.
- If a pitfall was a one-time infrastructure fix with no lasting constraint, remove it entirely.
- **Ask before installing packages, deleting venv, or committing.** Never assume.
- Use `todowrite` at the start of every session to track what's done and what's pending. Mark items complete as you verify them. Commit when a todo item is verified complete, not when everything feels done.
- Don't re-run tests that already passed — same binary + same inputs = same results.
- Check `git status` once at session start, then work from the known state.
- Don't re-read files you already read this session — you know the content, move on.
- **A number in this file or in `docs/research.md` is a measurement, not a target.** Re-measure before citing one; do not carry a figure across a change that could have moved it.

## Overview

NESRecomp recompiles NES 6502 → native C via a two-part system:

- **Recompiler** (`external/nesrecomp/recompiler/`): Per-instruction codegen (`cyc_codegen.c`) — one labeled C block per ROM instruction with every CPU cycle's bus activity spelled out, entered per (PRG bank, CPU address).
- **Cycle backend** (`external/nesrecomp/runner/cyc/`): Cycle-accurate console model (6502, PPU, APU, DMAs, mappers in `hw_*.c`) + host (`cyc_host.c`: input schedules, screenshots, frame-logs, TCP). Built per game into `build-cycle/nes_game`.
- **`src/game.toml`**: Recompiler config. Currently carries **one thing** — the display `name`. No discovery tuning, no hook sites, no seeds. The stock ROM needs none, and that is measured, not assumed.
- **`src/crys_host_extras.c`**: the only game-specific C in the tree. Holds the **`--record-input` playthrough recorder**, the overscan crop (`present`) and the `CRYS_TRACE` scroll diagnostic (level 1 summary, level 2 per frame, level 3 per scanline). Nothing else, and nothing that writes guest state.
- **`tools/play_record.sh`**: plays the game in a window and records what the guest actually read, as a vector replayable with `--input` — plus a **save state**, so the capture pins the machine (RNG included) and a replay can be *checked* rather than hoped to match. `tools/state/` takes the states over the window's TCP debug server.
- **`CMakeLists.txt`** (repo root): the game project — it wraps the submodule's `runner/cyc/project.cmake` and adds `CXX` + `MODS` + `GAME_ID` + `HOST_EXTRAS`, because that file cannot express them. This is why the submodule is not edited.
- **`external/nesrecomp/`**: pinned engine submodule, tracking pristine `origin/master` with one active patch applied by `setup.sh` (`001-frame-state-capture`), so the checked-out tree is **expected to be dirty**. See `patches/active-patches.md`.
- **`external/recomp-ui/`**: pinned launcher (pre-boot settings dashboard) + in-game menu, compiled into the windowed `nes_game`.
- **`external/mesence/`**: MesenCE, the verification oracle. Fetched at setup, gitignored, never committed.
- **`build-cycle/`**: generated per-instruction C (gitignored, one revision dir per ROM/config) + the `nes_game` runner, `config.ini`, and `mods/`.

Build: `./build_and_run.sh` (windowed) or pass host flags (`--frames`, `--input`, `--shot-every`) for headless scripted runs.

### Current state — read this before doing anything

**Measured 2026-10-16, on the stock ROM, with no game-specific code of any kind:**

| | |
|---|---|
| Boots and runs | Yes. Intro sequence, `CRYSTALIS` title screen, `START / CONTINUE` menu by frame 2500 |
| Cycles/frame | ~29,779.7 against an NTSC model value of 29,780.5 |
| Native coverage | **100%** at boot and in gameplay — **10,307** seed roots across 21 banks; 0 interpreted ROM cycles at boot, 3 and 6 on the two playthroughs (§3) |
| Mods | **Two** — `crystalis.overscan-crop` (the 248×222 crop) and `crystalis.widescreen` (a wide canvas whose margins are backdrop, because there is no off-screen world). Both off by default (§ "Display mods") |
| Engine patches | **One** — `001-frame-state-capture`, strictly additive and opt-in (`patches/active-patches.md`) |
| Verified against an oracle | **MesenCE — 60-frame boot AND two played sessions (2,895 and 14,434 frames)**, the second covering a shop, a save, a death and a restart. Picture median 15 px differing over 1,085 gameplay frames; CIRAM byte-exact on 77.8%. Byte state diverges progressively in both, every class understood and none visible (§ "Co-simulation") |

**The accuracy claim is bounded, and the bound matters.** A 60-frame boot and
**two played sessions** (2,895 and 14,434 frames — the second covering a shop, a
save, a death and a restart) have been co-simulated against MesenCE
(§ "Co-simulation"). At boot, CIRAM and OAM are byte-exact. Across both
playthroughs the picture agrees — median 15 differing pixels of 61,440 over 1,085
gameplay frames — but **the byte state diverges progressively**, every class of
it understood as a counter read a fraction of a cycle apart, and none of it
visible. "It renders correctly" is supported; "its state is byte-exact" is not,
and on a game this timing-sensitive (§ "This game is frame-timing sensitive") no
two independent implementations would be.

**The sibling project at `~/Documents/Super Dodgeball Recomp/` is the structural
template** — build layout, tooling shape, documentation conventions, verification
discipline. Its *game-specific* findings (sprite flicker, widescreen, margin
sprites, MMC1, its ROM addresses) are **not** inherited and must not be carried
over as fact about Crystalis. Its `tools/` are worth porting on demand; see
`docs/plan.md`.

### ROM Specifications
- **ROM**: `roms/Crystalis (USA, Europe).nes` — iNES 2.0 (SNK 40th Anniversary Collection release)
- **Mapper**: 4 (MMC3)
- **PRG ROM**: 256 KB (16 × 16KB) · **CHR ROM**: 128 KB (16 × 8KB), no CHR RAM
- **Mirroring**: **Horizontal** · **TV System**: NTSC · **Battery**: Yes, 8 KB NVRAM at `$6000-$7FFF`
- **Payload CRC32**: `BBE393DB` (payload after the 16-byte iNES header) · **SHA-1**: `b96979921e09a1037a3de17d86f88a119d1a495a`
- **File size**: 393,232 bytes (16-byte header + 393,216 data)

### Key References
- **`docs/research.md`** — ROM specs and the header-bit trap (§1), the first run and its measurements (§2), native coverage and the hook-site consequence (§3, §3.1), display mods: the overscan crop that ships and why a fixed rectangle cuts real art (§4), co-simulation against MesenCE (§5), the played sessions (§6, §10), battery saves (§7), sprites (§8), MMC3 scanline IRQ (§9), the `--ram-init` dependence (§11), published TASes and why none replay here (§12), what is not yet measured (§13), tooling traps (§14), open questions about this cart (§15)
- **`docs/plan.md`** — the open-items list, in priority order, each with what would close it
- **`README.md`** — quick start, headless flags, and "Notes from the trenches"
- **RetroPortingToolKit Docs**: https://github.com/RetroPortingToolKit/RetroPortingToolkit.com/tree/main/data/docs

## Setup & Build

```bash
./setup.sh                                          # one-time: submodules, patches, MesenCE, first build
./build_and_run.sh                                   # windowed, play it
./build_and_run.sh --frames 3000 --ram-init zeros --miss-log tmp/miss.txt
```

```bash
./setup.sh    # Handles venv, submodule checkout, MesenCE, blargg ROMs, cycle backend build
```

- **First build takes ~35 minutes** on 32 cores, nearly all recomp-ui. Not a hang.
- **Venv**: `venv/` carries Pillow + numpy and is the interpreter for **everything** in `tools/`.
- **Never recreate `venv/`** — it is the one interpreter `tools/` uses
- **Never `pip install`, `apt install`, or run any package installer without asking first**
- **New packages go in `pyproject.toml` first**, then `venv/bin/python3 -m pip install -e .` — and a dependency that nothing imports is one fewer thing to be missing at run time

### Build requirements that are load-bearing

Both scripts pass these explicitly. Removing either breaks the build, usually
silently or confusingly.

- `-DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2` — the engine's vendored SDL2
  ships **Windows libraries only** (`lib/x64/SDL2.lib`, no `.so`) and its config
  file sets `SDL2_FOUND TRUE` unconditionally. The engine *prepends* it to
  `CMAKE_PREFIX_PATH`, so without `SDL2_DIR` the default search finds the Windows
  import lib and the link fails.
- `-DNESRECOMP_RECOMP_UI="$PWD/external/recomp-ui"` — the engine's auto-detect
  only looks in `${CMAKE_SOURCE_DIR}/recomp-ui`. Miss it and the build
  **succeeds**, producing a window with no launcher and no in-game menu.

### MesenCE installation
Three options (`setup.sh` tries, in order: existing binary → clone and build → report a download URL):

- **Pre-built binary** from the MesenCE releases page → extract and copy `Mesen` to `external/mesence/Mesen`
- **Build from source**: `cd external/mesence && USE_GCC=true make -j$(nproc)` (needs a .NET SDK; `dotnet` is **not installed on this machine**, so the source build will not succeed here and the prebuilt path is the one that matters)

## Running

```bash
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" [--frames N] [--input schedule] [--shot-every N --screenshot shot.png] [--present-out p.png --present-every N] [--crop N] [--mods-root DIR] [--mem-frame N --mem-out mem.txt] [--miss-log seeds.txt] [--align 0-3] [--save-file FILE] [--frame-log-at mesen --frame-log frames.bin]
```

- **Interactive**: bare run — window opens, keyboard/gamepad input works
- **Headless**: any of `--frames`/`--input`/`--screenshot` implies headless — no display needed
- **Deterministic**: always pass `--ram-init zeros` for comparable runs (pattern RAM otherwise)
- **ROM** must be at `roms/Crystalis (USA, Europe).nes` (gitignored)
- **Snapshots**: `--frame-log-at mesen --frame-log frames.bin` writes per-frame CYCFRAME-v2 snapshots (CPU RAM, CIRAM, palette indices, OAM, picture indices) for the co-simulation diff
- **Battery saves**: headless runs persist **only** with an explicit `--save-file FILE`. A bare headless run silently saves nothing, which reads as "saves are broken". `--no-save` disables both.

### The two output-path traps

- **`--screenshot PATH` writes `PATH` *and* `PATH_<index>.png`** when PATH has no
  `%` directive. `--screenshot tmp/x/shot.png` yields `shot.png` and
  `shot.png_02500.png`. Use an explicit `%05d` pattern; expect the stray literal
  file alongside it.
- **Every screenshot/frame-dump run gets its own subfolder under `tmp/`**
  (`tmp/<what-it-is>/`), never the shared top level and never an existing
  investigation's folder. A per-frame run writes tens of thousands of files and
  gigabytes; loose in `tmp/` they are impossible to tell apart and impossible to
  delete selectively. Delete the folder when the investigation is over, and say
  what it was before you do.
- **`tmp/` is scratch, so anything a reproduction depends on does not live there**:
  input schedules and vectors go in `tas/vectors/`, analysis scripts that back a
  research.md claim go in `tools/`. A `--frames`-style command pasted into
  research.md must name only paths that exist in a fresh clone — never `/tmp/…`,
  which is machine-local and gets cleaned. **This includes an absolute path to a
  third-party download**: those files are cited by URL **and sha256**, never
  committed, and the claim stands on the numbers in the text plus the committed
  tooling that derives them. Before writing a command into research.md, ask
  whether it could be pasted into a clean checkout and run.

### The cheap invariant check on every run

The run's last line reports cycles and native share:

```
mode=native frames=3000 cycles=89339117 native_cycles=89330766 (100.0%)
  interpreted: ROM 6 (0.0%, add to cycle_seed_file)  RAM 8338 (0.0%, ...)
```

`cycles / frames` must land near `341 × 262 / 3 = 29780.5`. **A run that is not
near 29,780 is not timing right**, and that is the first thing to check before
looking at anything else.

## Critical Rules

### Never do these without asking the user first:

1. Never install packages (apt, pip, snap, flatpak) without explicit approval
2. Never recreate `venv/`
3. Never run `sudo apt-get install` without asking
4. Never commit without asking — always present what changed first
5. Never remove pip packages without asking
6. Never download .deb files or extract packages without asking
7. Never modify generated C code in `generated/` directly — regenerate via NESRecomp
8. **Never run `git checkout HEAD -- <file>` or `git restore <file>` on modified files** — always back up to `/tmp/` first (e.g., `cp <file> /tmp/<file>.bak`)
9. **Never revert working changes without asking** — `git checkout`, `git restore`, and `git stash` all destroy uncommitted work
10. Never embed ROM-derived bytes in tracked source — no tile/CHR/nametable/attribute/palette arrays, no `.db` dumps, no multi-line disassembly excerpts. Addresses, sizes, and hashes are facts and fine; bulk bytes are not.
11. **Write commit subjects about the diff, not the topic.** See § Commit Messages
    below. A subject must be answerable by reading it alone, months later, without
    opening `docs/plan.md`.

### System state:

- **`dotnet` is not installed on this machine**, so MesenCE cannot be built from
  source here. The prebuilt binary path is the one that works.
- **MesenCE binary lands at `external/mesence/Mesen`** — gitignored, fetched at
  setup. xvfb-run + a sandbox that owns the *binary and its `settings.json`* for
  headless runs (see the MesenCE section).
- **One interpreter for `tools/`: `venv/bin/python3`**, with Pillow and numpy
  installed and working. System `python3` also has Pillow + numpy at *older*
  versions, so a script that passes under one can fail under the other — always
  use `venv/bin/python3` for anything in `tools/`, and never mix them in one
  command.
- Build output is in `build-cycle/` (gitignored; windowed SDL build).
- ROM files are gitignored and must be placed in `roms/` manually.
- **MesenCE is the oracle** for this project, when co-simulation starts. Frame
  reference generation uses the MesenCE binary directly with `--testRunner` mode
  and the Lua API (`emu.getScreenBuffer()`). Co-simulation compares cycle-backend
  state (`--frame-log`) and screenshots against MesenCE references.

### Code and build constraints:

- `external/nesrecomp` is a git submodule — changes there need a separate `git commit`, and must not be made at all without going through `patches/`
- `external/recomp-ui` is a git submodule — **never edit it in place, never commit in it**. Build it from the pinned revision; do not mix headers across revisions (append-only ABI)
- Generated C code is gitignored — do not edit directly
- `src/` ships **config only** — currently just `game.toml`. No game bytes: the cycle project reads the user's ROM at configure time (identity-checked) and the binary takes the ROM path at launch.
- Debug byte dumps belong in `tmp/` (gitignored scratch), never in `src/`. Confirm offsets with `tools/dis65.py` plus a python byte-compare against the ROM before coding.
- **Pre-commit self-check**: `git status --short` and `git ls-files | grep -Ei '\.(nes|png|ppm|bin|zip)$'` must show no game-derived blobs; any new `static const uint8_t …[]` in `src/` needs ROM-provenance justification or gets rejected.
- Every third-party addition ships with provenance + license + posture, recorded at add time (never as later cleanup): who made it, under what license (or "no license file found"), and how redistribution is avoided — submodule pointer (own license, never vendored), gitignored + user-fetched (test ROMs, oracle binaries), or credited test fixture (vectors keep in-file + README author credit, link pages instead of re-hosting). Code/deps go in `NOTICE.md`; test data goes in the nearest README.
- Installed packages (pip/apt) are not distributed — no attribution needed. Code you write from specs (parsers, harnesses) is yours. Data files you didn't create keep their credits intact — never strip author info.
- **nesrecomp submodule tracks pristine `origin/master`** (`mstan/nesrecomp` @ `2b4fcdb` — the pin must stay fetchable upstream; never commit in the submodule). The checked-out tree is **expected to be dirty**: one active patch, `001-frame-state-capture`, applied by `setup.sh`. `git -C external/nesrecomp diff --stat` must show exactly `cyc_render.c | 57`, `cyc_render.h | 16`, `hw_ppu.c | 4`, all insertions, no deletions. Anything beyond that is ours to explain before anything else.

## Known Issues (Current State)

### Native coverage is 100%, and a boot is not a ROM

`src/cycle_seeds.txt` carries **10,307** roots across 21 banks and
`[game] cycle_seed_file` is wired. 0 interpreted ROM cycles at boot; 3 and 6 on
the two recorded playthroughs.

**Seed from the deepest route you have, never from a boot, and never from a
single playthrough.** An idle 5,000-frame boot gave 1,811 roots across 8 banks
and left gameplay at 49.4%. Each recorded playthrough then overlapped the file by
**exactly one address** — the first added 5,831, the second added 2,665 and
opened three banks (`$1F`, `$20`, `$21`) nothing had touched, which is where the
shop, equipment and save code lives. A boot-seeded file makes this cart hookable
on its title screen and not in a dungeon.

`--miss-log` merges across runs and never subtracts, so the file only grows. The
ending and a boss are not covered by any recorded route yet.

**Seeds are for hookability, not speed.** 86.2 s → 82.0 s over 10,000 frames is
**4.9%**, and extending into gameplay added 2.1% more — real, reproducible, and
far too small to be the point: the LLE PPU is the bottleneck and the interpreter
never was. Do not reach for the seed file as a performance knob.

They exist because **a `[[mod_function_hook]]` site only exists in recompiled
code.** `hook_site_here()` returns false for an interpreter block, so a hook at
an address discovery never reached **compiles cleanly, binds at startup, reports a
non-zero callback count, and never fires** — looking perfectly healthy and doing
nothing.

**The proof they changed nothing else**: seeded and unseeded builds produce
**byte-identical frame logs** — 8,129,532 bytes over 60 frames, and 392 MB over
the 2,895-frame playthrough, re-verified after every extension. Re-run that `cmp`
after any seed change; if it ever comes out different, the seeds are wrong and no
amount of green elsewhere will show it.

`--miss-log` merges across runs, so a run that reaches new states **adds** lines
and never removes them. Commit an extension together with whatever finding needed
it, not on its own.

### `game.toml` is nearly empty, and each absence is deliberate

- **No `cycle_seed_file`** — see above. Required before mods, not before running.
- **No `[[mod_function_hook]]` sites** — none needed; there are no mods.
- **Never add a hook's content key as `bytes`** unless you intend to commit
  ROM-derived bytes. Use `length` + `crc32` (CRC-32 of those bytes at the
  address, per `nes_crc32()`), which keeps the bytes out of the repo.
- **Hook sites declare no `id`** — they bind to plugins by address. Sharing one
  `id` across several sites fails `cyc_hooks_validate`.
- **No battery/SRAM declaration** — and adding one would be a mistake.
  `[[sram_map]]` is *not* a battery declaration: it declares ROM **code** mapped
  through SRAM (Zelda's `$6C90 → $A500`). This cart's 8 KB NVRAM comes entirely
  from the iNES header's battery bit plus the NES 2.0 size nibble, and the engine
  wires it to `$6000-$7FFF`, MMC3's `$A001` protect bits, state, and save files
  with no configuration.
- **`output_prefix` is inert in a cycle build.** The codegen bridge always passes
  `--output-prefix game`, which wins over the key. Generated files are always
  `game_cyc.c` / `game_cyc_bNN.c`.
- **Most classic `game.toml` directives are ignored by the cycle backend.**
  `bank_switch`, `trampoline`, `inline_dispatch`, `inline_pointer`, `known_table`,
  `split_table`, `replace_func`, `force_interp`, `data_region`, `merge_*`,
  `[[ram_read_hook]]`, `[functions]`, and `push_all_jsr` /
  `disable_ptr_scan` / `disable_secondary` / `deduplicate_functions` are parsed by
  the loader and then **unused** by `cyc_codegen.c`. They are legacy
  function-level codegen. **Do not copy them from an older NESRecomp port
  expecting them to work.**

### A malformed `game.toml` fails silently, and that is the worst failure mode here

If the TOML does not parse, the recompiler falls back to defaults and **the build
still succeeds**. Validate every regen on the coverage line: it must show resolved
entries and no "could not load game config". A dropped key looks exactly like a
key that was never needed.

Related: TOML tables do not extend. `addr = 0x1234, bank = 0` on one line is
invalid TOML ("extra chars after value") and silently drops the entry.

### Do not patch the ROM header

`flags6 = 0x42` looks like it encodes vertical mirroring if you read `0x42 & 3`,
because **bit 1 of flags6 is the battery bit, not a second mirroring bit** —
nametable arrangement is bit 0 alone, and it is 0, so it is **horizontal**. The
ROM confirms this on its own: exactly one `STA $A000` exists — at **`$F2D3`**, in
the fixed bank, right after `LDA #$01` — and MMC3 `$A000` bit 0 = 1 selects
horizontal. The count holds across all 32 banks; a second candidate, `STX $A000`
in bank `$0E`, is a table of paired constants that decodes as an instruction by
coincidence (research §9.5).

Patching the header would change `nes_cart_identity`, which the generated code
and the runtime's own image check are keyed to. **Leave the header alone.**

### The right side of a co-simulation run is not obviously obtainable

Crystalis generates dungeons and derives loot/enemy placement from an RNG in RAM.
If the cycle backend and MesenCE do not agree on the RNG state before the first
roll, the two sides diverge within seconds and every later frame is noise. Check
this with a **60-frame boot comparison** (before any RNG is touched) and extend
forward frame by frame to find the first divergence — do not diff a 600-frame run
and reason about the result. See `docs/research.md` §6 and `docs/plan.md` item 1.

### Windowed and headless runs can be different games

This was measured on the sibling project, not here, and it is recorded because it
will silently invalidate a capture if it recurs: two windowed runs of one schedule
were byte-identical, but a **headless replay of that same recorded vector
diverged at frame 4** and ended on different game state. Pacing cannot cause it (a
cycle model runs a fixed cycle count per frame regardless of host speed) and it
was never attributed.

**Do not assume a headless replay of a windowed capture reproduces it.** If a
reproduction depends on a played session, record it (`--record-input`) and analyze
the capture where it was made. Re-derive rather than citing the sibling project's
finding as fact about this ROM.

## Display mods

**An overscan crop ships** (`crystalis.overscan-crop`, feature `crop-overscan`,
off by default), and **it is the only display feature that ships.**
`docs/research.md` §4 is the record.

**Nothing can be *revealed*.** The PPU always generates exactly 256×240, so there
is no hidden picture and nothing drawn outside those columns is real.

**And nothing can be *widened* either — there is no off-screen world on this
cartridge.** Measured on the town, which is the one map in the playthrough that
pans: the machine's own frame is a **pure +40 px shift of itself** when the camera
moves 40 px (5.95%, against 27% at ±1), so the map is exactly one nametable wide;
the nametable does **not** slide with the camera (913 of 1,024 tiles byte-identical
across 5 tiles of travel); and `ciram_index()` drops v **bit 10** on reads *and*
writes while `HW_MIRROR_HORIZONTAL` takes CIRAM A10 from bit 11, so the PPU's coarse
X wraps inside 32 columns and **256 columns is a hardware ceiling on every screen**.
Research §4.7, §4.9.

**A wide canvas therefore paints no map.** `crystalis.widescreen` presents the
game's own 248×222 box centred with backdrop either side — the honest version of
what a wide canvas is on a 256-column game, and worth having for video output. It
does **not** show more of the game and nothing may imply that it does.

**It used to, and that is the third retraction on this question.** It shipped a
160-column world tile cache anchored on the camera, standing in for "the part of
the map the window is not holding" — the premise the paragraph above disproves.
The camera **wraps** (145 → 236 → 505), so `camx >> 3` took ~64 values for 32
physical columns, the same column was cached at two world positions, and the
margins showed **real map tiles at the wrong offset**: correct assets, wrong
location, a different area after the next pan. **A margin that shows real pixels
from the wrong place is worse than a margin that shows nothing**, and it is
invisible to any gate that checks colour rather than position. The cache is gone.
**Never anchor a world coordinate on a camera**: the camera is the window, and it
wraps.

### Reveal, crop and widen are three questions with three answers

| | question | answer here |
|---|---|---|
| **reveal** | is there picture outside 256×240? | **no** — the PPU generates exactly 256×240 and the rest is backdrop padding |
| **crop** | which pixels inside it does the game not use? | **248×222**, measured off the box the game draws inside |
| **widen** | does the game have more world than 256 columns? | **no** — the map is one nametable wide and the cartridge cannot address a second horizontal page |

A crop **removes** pixels; it does not reveal them. Never settle a crop feature by
the fact that nothing lies outside 256×240 — that fact kills every *reveal*, and
a crop invents nothing. What emulator videos actually show is a crop.

**The "widen" row has been wrong twice here, in opposite directions, and both times
for the same reason.** First it was declared impossible from a boot, which never
reaches a map that pans. Then it was declared *possible* from a camera range of
`[-7, 492)` read as "499 columns of world, streaming through a 256-wide window" —
which was a statement about the **camera**, and it was written into this file, the
README and `docs/research.md`. The rule that catches both is in §"Measure a
cartridge's world extent this way" below: **a camera or scroll range is a statement
about the window, never about the map.**

The game's own screen builder settles it independently: `$C67D`, called from the
NMI, is a descriptor-driven VRAM blitter that copies tile bytes verbatim out of
battery RAM into the nametable. **No map decoder and no per-frame expansion** — the
nametable is a screen drawn once, and the camera pans across it (research §4.10).

**Find the crop with "where does the game draw?", never with "is this edge
blank?".** Blankness is the wrong question on this cartridge and the wrong answer
was measured: the bands outside the game's box are tiled **art**, and the left
band is a cream bar on a town screen but flat backdrop on a dungeon screen, so a
flatness test reports a different margin per screen and the minimum over all of
them is **0** — a crop that does nothing.

**Anchor on something the game draws identically on every screen.** Crystalis's
status bar is a bordered box whose blue field is `x=12..251` inside a 4 px border,
so the box's outer edge is `x=8..255` and its bottom border ends at `y=225`. That
fixes left=8, right=0 and bottom=14 at once, and the top (4) is the depth of the
repeating leftover band above the game's own art. **248×222, asymmetric on
purpose** — MesenCE's own 8/8/8/8 removes a band that is 57.4% drawn art here, and
the right margin does not exist at all: the box closes on the last column.

`tools/overscan_crop.py margin` re-derives left, right and bottom from frames.

**A crop is presentation and must stay that way.** Prove it: `--frame-log` with
the crop on and off is byte-identical, and `--screenshot` stays 256×240 with the
crop on because that is the co-simulation path. `present` is the whole hook and
touches no guest state.

### Measure a cartridge's world extent this way, and no other

```bash
# level 1: the summary, over any run
CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 2500 --ram-init zeros

# level 2: per frame, over all 240 scanlines -> crys_scroll.csv
CRYS_TRACE=2 CRYS_TRACE_CSV=tmp/x/scroll.csv ./build-cycle/nes_game ... 

# level 3: per scanline, for the frames named in CRYS_TRACE_ROWS
CRYS_TRACE=3 CRYS_TRACE_ROWS=2600,2605 CRYS_TRACE_CSV=tmp/x/rows.txt ...
```

```
crys: 2500 frames, scroll x 0..496  y 0..479
      6 frames scrolled past column 255, first at frame 2468
crys: horizontal nametable pages $2000 vs $2400 differ in 0 of 1024 bytes   <- ALIASED
```

1. **Never infer a world extent from which nametable pages differ.** On a
   horizontally mirrored cart the two *physical* pages are `$2000` and `$2800` —
   the pair of **vertical** nametables. Whether they differ says nothing about
   horizontal extent. Read the engine's **mirroring-aware accessor**
   (`cyc_render_nametable`), or the game's scroll.
2. **Never read the nametable's capacity as the world's width — and never read the
   camera's range as it either.** These are the same error in opposite directions and
   **both were made here**. `$2400` aliasing `$2000` establishes that the
   *nametable* is 256 columns; it says nothing about the map. And the mirror of that
   mistake is worse, because it looks like progress: a camera range of
   `[-7, 492)` was read as a **499-column world** and written into three files.
   *A camera or scroll range is a statement about the window, never about the map.*
3. **Ask whether the picture shifts. That is the test, and it is one build.**
   This is the rule that was missed twice, and it settles the question without any
   archaeology:

   ```bash
   venv/bin/python3 tools/world_extent.py before.png after.png
   ```

   A **clean peak at a shift equal to the camera delta** means the picture *is* the
   nametable shifted — the map is whatever the nametable holds and the camera is
   panning across it. **No peak anywhere** means something is being rewritten as the
   camera moves, so the nametable is a window into a wider map. On the town it peaks
   at +40 px for a 40 px camera move, at 5.95% against 27% at ±1 (research §4.7).

   **Search signed shifts.** The one-sided version of this search reads as "no peak,
   so the world is wider", which is how the 499-column claim survived review — the
   peak is at **+40** and the camera moved **−40**. `world_extent.py` searches both
   and proves the effect in either argument order.
4. **Measure on a map that pans, never on a boot.** A boot's horizontal scroll is 0
   or near it, because no map on the boot path pans — and a boot is what produced
   the *first* wrong conclusion. Replay a recorded route and then hold one
   direction:

   ```bash
   # tas/vectors/crys_town_right.input = crys_playthrough.input + "2750 RIGHT"
   CRYS_TRACE=2 CRYS_TRACE_CSV=tmp/x/scroll.csv ./build-cycle/nes_game \
     "roms/Crystalis (USA, Europe).nes" --frames 6000 \
     --input tas/vectors/crys_town_right.input --ram-init zeros
   ```

   Measured: camera 145 → 236 held RIGHT, and 505 (world x -7) held LEFT. **That
   range is the camera wrapping**, over a map one nametable wide, and it states
   nothing about the map (research §4.7, §4.8 mistake 3).
4b. **Check the wiring before believing any extent.** `ciram_index()` builds the
   CIRAM address from `v` bits 0–9 plus `hw_cart_ciram_a10()`, and
   `HW_MIRROR_HORIZONTAL` takes A10 from **bit 11** — so **bit 10, the horizontal
   page bit, is dropped on reads and on writes**. On this cart the PPU's 6-bit coarse
   X therefore wraps inside 32 columns and no screen can exceed 256 columns. That is
   a hardware ceiling, and it holds regardless of what any measurement says.
5. **Level 1 cannot answer this, and neither can level 2 over a route where the
   camera is stationary.** Over the recorded playthrough the camera sits at world
   x 273 for 140 frames and then walks down, which a min/max and a "first frame
   past 255" line both report as one steady value. Per-frame, and the range's
   two ends, is what is needed.
6. **Sample every frame, not just presented ones.** A compositor only runs on a
   presented frame, so a measurement taken inside one silently misses most of the
   game. `crys_frame_end` samples unconditionally for exactly this reason.
7. **Scan every scanline, not two.** The game splits the scroll mid-frame (§9), so
   rows 0 and 239 are two of several bands and one of them is the **status bar's**,
   pinned by the MMC3 IRQ handler rather than by a camera. A one-camera-per-frame
   margin smears the map sideways along the HUD.
8. **The world's bounds are the game's, not ours.** Anything outside them is
   backdrop — never a wrap, and never a reconstruction. The sibling's guard is
   the shape to copy:

   ```c
   /* Is this world column one the game can ever display? */
   static int sdb_ws_in_bounds(int wx) { return wx >= SDB_WS_LO && wx < SDB_WS_HI; }
   ```

   **A camera clamp is a gameplay limit, not a map width** — and on this cart there
   is no compressed map to ask instead, which is why rules 2–4 exist. The sibling's
   `SDB_WS_LO`/`HI` come from its map data; a substitute read off the camera is
   exactly the mistake that cost a feature here.
9. **A mod only earns its place once item 0 exists.** Before the oracle
   comparison, a display feature is being tuned against a build nobody has
   checked. Item 0 is closed, so this no longer blocks anything.

### Never compare a cropped picture against an uncropped oracle

MesenCE's `getScreenBuffer()` **deliberately ignores the overscan setting** —
`LuaApi::GetRenderedFrame` calls `SendFrame(..., enableOverscan=false)` while
`VideoDecoder::DecodeFrame` passes `true`. So `getScreenSize()` stays 256×240 at
every setting and `emu.takeScreenshot()` is the only Lua route to the crop;
`getDrawSurfaceSize()` reports the geometry. Compare like with like: both sides
cropped, or neither.

## Recording a played session

**The title screen is on an attract timer.** It is on screen roughly frames
2250–2505 of an idle boot and input outside that window is ignored, not queued.
Three hand-written vectors tried to reach gameplay and all missed; two were
misread as "the game ignores input". `tools/play_record.sh <name>` plays the
game in a window and records what the guest actually read via `--record-input`
(built on the `CycHostExtras::input` callback), so the game decides when input
lands.

**A capture now pins the machine, not just the inputs.** A vector carries the
inputs *to* a run; the RNG that rolls Crystalis' dungeons and loot is ordinary
guest RAM, so a headless replay of a vector is a *candidate* for the run, never a
guarantee. So the script also writes a **save state** (`state.bin`, and
`probe.bin` to check a replay against) via `tools/state/state_anchor.py`, which
takes them out of the running window over the host's TCP debug server — the
windowed host has no `--save-state` flag, only a headless one does. Research §16.

**Measured route from power-on to the naming screen** (so a hand-written vector
has a chance, and so a recorded one can be sanity-checked): `START` pressed at
frame 2400 leaves the title screen; the story intro runs from ~3100; the
character-naming keyboard is up from ~5400 and **START/Enter skips it**. Past
that the game needs real play, which is what the recorder is for. That route is
also why `CRYS_ANCHOR` defaults to 2400.

| knob | default | what it does |
|---|---|---|
| `CRYS_ANCHOR` | `2400` | frame to write `state.bin` at; **0 disables it** |
| `CRYS_ANCHOR_PROBE` | `0` | frames later to write `probe.bin`, so the anchor is *checked* rather than merely taken |
| `CRYS_ANCHOR_PORT` | `9091` | port for the helper |
| `CRYS_VECTOR` | off | replay a recorded `--input` **through the window**, unattended — `--window-input`, not `--virtual-pad` |
| `CRYS_TCP` | off unless anchoring | the window's debug server. **One client at a time** (`cyc_tcp.c`) |
| `CRYS_EXTRA` | none | any other flags, **appended to every printed replay command** |

- **`tools/play_record.sh` runs until you close the window** (`CRYS_UNLIMITED`
  defaults to 1, unlike the sibling project's 0). The `[frames]` positional is
  ignored unless `CRYS_UNLIMITED=0`. `CRYS_SHOT_EVERY` defaults to 10 rather
  than 1 for the same reason: a run that reaches gameplay is tens of thousands of
  frames, and one PNG each is tens of thousands of files in `tmp/`.
- **Close the window normally, never `SIGKILL`.** The `# N frames, M input steps`
  trailer is written from the destructor; without it the replay covers the wrong
  number of frames and reads as "the artifact did not reproduce".
- **The frame you ask for is not the frame you get.** The window dispatches the
  request a host loop later, so the anchor landed **3 frames late once and 5
  twice** on this ROM for the same request. `anchor.json` holds the frame the
  **server reported**; never recompute it downstream from what was asked for.
- **`--save-state M` saves after frame M ran** (header carries M+1), so window
  frame F is headless `--save-state F-1`. And `--frames` after `--load-state` is
  the **total**, not the frames after the load. Verified byte-exact (§16.1).
- **One `nes_game` per mods directory, and the replay needs `--mods-root`.**
  `build-cycle/mods/state.toml` is shared mutable state, so the script snapshots
  the catalog to `mods/` in the capture directory and points every printed replay
  at **that**. This is not tidiness: the window reads `build-cycle/mods`
  unconditionally with no flag to redirect it, while the headless host reads
  **nothing** without `--mods-root`, so a replay without it is 122 960 bytes short
  (a 122 952-byte `MOD ` chunk plus its 8-byte header) and `state_check.py`
  reports `DIFFERENT SIZE` on every capture — a red that reads as "the anchor
  drifted" and is not (§16.4).
- **The window config is written from scratch, not derived.** It used to `sed`
  three keys out of `build-cycle/config.ini` and inherit everything else — a file
  the launcher and the in-game menu both rewrite, so a capture was a function of
  shared mutable state nothing recorded. Now five keys are pinned explicitly and
  the host fills in the rest on exit. Two consequences: **`build-cycle/config.ini`
  is no longer a prerequisite**, and **there is no `VSync` key** at this pin
  (`grep -rn VSync runner/cyc/` matches only SDL2's headers), so the old `sed` line
  pinned nothing while looking as though it had. Do not add it back.
- **A flag that changes the machine must reach the replay command.** That is what
  `CRYS_EXTRA` is for, and why `--mods-root` is printed on every one. A capture
  and the run measured from it that differ by a flag nothing printed are two
  machines for a reason you cannot see. `CRYS_EXTRA` **refuses `--ram-init`**:
  the script passes `zeros`, a replay must match it, and extras land last — so
  that override is the one way to make a capture silently unreproducible.
- **A windowed run and a headless replay of the same vector are not guaranteed
  to be the same run.** The divergence itself was measured on the sibling project,
  not here, and this cart has never re-derived it. **What is measured here is
  that an anchored replay matches its window**: three captures, 0 differing guest
  bytes at 9 frames past the anchor (§16.2). Treat that as one run's number — every
  anchor landed on the title screen, and the sibling found the onset
  content-dependent. Analyse a capture where it was made: `trace.log` is the
  ground truth and needs no replay.
- **Check the gate can go green before believing a red.** It can, and it did —
  three times. The first version could not, for the `--mods-root` reason above,
  which is the whole lesson: a permanently red gate teaches you to ignore red.

## NESRecomp Submodule Status

**Tracks pristine `origin/master` (`mstan/nesrecomp`, pinned at `2b4fcdb`).** The
pin stays fetchable upstream; never commit in the submodule. **The checked-out
tree is expected to be dirty** while a patch is applied, and that dirt must be
exactly the patches: `git -C external/nesrecomp diff --stat` should match
`patches/active-patches.md` line for line, and anything else is ours to explain.

**One patch is active**: `001-frame-state-capture`, which copies the frame's own
nametables, palette and pattern window out of the PPU at dot 1 of line 0. It is
**77 insertions, 0 deletions**, opt-in, and every accessor it adds falls back to
the identical live read when nothing enabled it. It exists because at a frame
boundary the live accessors return the **next** frame's map — a game writes its
tiles in vblank, which is the gap between one frame finishing and the next
starting — and no host callback sits inside that gap.

Any patch must be **strictly additive** — it may enable something the engine
refused, but must not change behaviour for a game that did not ask, because every
other recomp depends on the engine being a no-op for it. `setup.sh` applies
`patches/*.patch` after every submodule checkout, so a dirty tree is normal once a
patch exists and would be documented in `active-patches.md`. See
`patches/README.md`.

## Codegen Notes

- One labeled C block per ROM instruction, entered per (PRG bank, CPU address); static jumps/branches compile to `goto`s, `cpu.pc` written only when control leaves compiled code
- Frame boundaries are PPU-driven; `--frame-log-at mesen` aligns snapshot records to Mesen's frame end
- Discovery starts at the three vectors in the fixed last bank and walks static control flow. For mapper 4 the fixed slot is the last 8 KB; banks are addressed in 4 KB units in seed lines, and **the cycle backend's bank numbering differs from the legacy function-level codegen's** — do not assume a number carries over.
- The recompiler also supports `[[mod_function_hook]]` (content-keyed subroutine hooks). **None are declared yet.**

## Co-simulation against MesenCE

`tools/tas/` is ported and **passes** over a 60-frame boot (research §5). The
gate is:

```bash
venv/bin/python3 tools/tas/run_tas.py --tas tas/crys_boot.tas.json \
  --frames 60 --out tas/runs/boot60s --shot-stride 1
venv/bin/python3 tools/tas/diff_tas.py tas/runs/boot60s
```

### THE TRAP: the two sides label frames one apart

Comparing cycle frame N against Mesen frame N reports a **permanently red gate**
on a handful of RAM bytes carrying a constant ±1 or ±2 — on a build that is
actually correct. That signature is a *constant* offset on per-frame counters, not
a drift, and it means the two harnesses snapshot at different points on the frame:

| | cycle N vs mesen N | cycle N vs mesen N−1 |
|---|---|---|
| `$06FF`, `$0004`, `$07DA`, `$06CF` | 0–39 of 42 | **42 of 42** |

`diff_tas.py` measures the shift on every run and prints the score for each
candidate, so a change in alignment is visible instead of hidden:

```
frame alignment: cycle N vs mesen N+1  (RAM mismatches for each
candidate -- k+1:14  k+0:258  k+2:263  k-1:439  k-2:586)
```

**Do not "fix" a red co-simulation diff by editing guest-visible state, and do not
assume the same index means the same frame.** Find the first divergent frame, and
check whether it is a constant offset on a counter before treating it as a bug.

### THE SECOND TRAP: there are TWO alignments, not one

The **picture** and the **state** snapshot at different points in the frame, so
they need **different shifts**. Measured on one run:

| | cycle N vs mesen N | vs N+1 |
|---|---|---|
| picture (frame 2000) | **0 px** | 3 px |
| picture (frame 2700) | **113 px** | 16119 px |
| RAM (60-frame boot) | 258 | **14** |

Deriving one shift from RAM and reusing it for pictures compares them a frame off.
`diff_tas.py` now detects and prints the picture alignment separately.

### Never map either side to palette indices to compare pictures

Cross-renderer palette emulation differs, so nearest-match in `g_nes_palette`
assigns different indices to the same colour: it reported **0.0% match** on
frames that are visibly identical. Compare per-channel RGB with a tolerance
instead — **64/255**, measured: palette noise stays under it, content differences
blow past it immediately. And the picture layer is **not a gate**; the tool says
so. Trust CIRAM and look at both sides.

### What a real divergence looks like, and what does not

Over a full 2,895-frame playthrough (research §6) the two sides still look
**identical** while the byte state differs. **It starts at frame 215, not 1980**
— 1980 is only where the magnitude jumps from 2–10 bytes/frame to ~150.

Every divergent address is a value on opposite sides of a wrap: `$06FF` reads
`F0` on ours and `00` on Mesen, `$0008` reads `00` and `FF`. That is one counter
sampled just before and just after a rollover, not two different computations.
The OAM-shadow addresses (`$0245`-`$0281`) are the game's sprite-list
bookkeeping acting on those counters.

**So a large byte diff is not by itself a bug report.** Check which addresses,
whether it accumulates, and whether the picture moved. Per-frame shift selection
does not rescue a genuine divergence — it changed nothing (187 clean frames vs
188), which is how to tell the two apart.

### This game is frame-timing sensitive — do not over-read any of this

Delaying **every input edge by one frame**, MesenCE against itself, produces a
**visible** picture difference from frame 320 and a 27%-of-screen difference by
frame 2000. So byte-exact state over thousands of frames is not attainable by any
two independent implementations, and a sub-frame sampling difference will always
become a state difference. The only question is whether it stays invisible, and
the strength of the result here is that the two sides agree on the picture for
all 2,895 frames — which means they agree on which frame each of 37 input edges
landed on.

### Known-benign residuals

Masked or understood; a new one is not benign until it is understood:

- **Sprite palette entry-0** — `$3F10/$3F14/$3F18/$3F1C` are the same physical byte
  as the backdrop `$3F00` on hardware; hardware mirrors them, the engine's palette
  RAM keeps stale power-on bytes. Rendering is unaffected. Masked in `diff_tas.py`.
- **`$01FA`** — a fast counter oscillating `0x98 ↔ 0x9A`, read ±2 depending on
  sub-frame sampling phase. The only byte in 2 KB of RAM not byte-exact.
- **Boot frames 0–2 CIRAM** — `--ram-init zeros` covers CPU RAM only, so
  uninitialised CIRAM differs at power-on. The game fills it within a few frames;
  **CIRAM is byte-exact from frame 3.**

### MesenCE invocation traps

- **`--ram-init` defaults to `pattern`, and every vector in this repo was recorded
  with `zeros`.** The game reads uninitialised RAM for branch decisions — under
  `--ram-init ones` the naming-screen prompt does not render and an NPC picks a
  different conversation — so a replay without the flag walks a completely
  different path (research §11). **Always pass `--ram-init zeros` explicitly**,
  including when just checking a vector still works.
- **Never run `Mesen` bare.** It opens a GUI. Headless means `--testRunner` plus a
  Lua script, and `--version` is not a flag.
- **The sandbox must own the executable.** MesenCE reads `settings.json` from the
  directory its binary sits in, **not** `$HOME`. Overriding `HOME` alone silently
  runs the real user config. `run_frames.sh` and `run_tas.py` both copy the binary
  plus its `.so`s and its `settings.json` into a temp dir.
- **`xvfb-run` word-splits a program path containing spaces.** It execs via
  `sh -c`, so this repo's own path breaks it *even when quoted*. `cd` into the
  sandbox and run `./Mesen`. Relative ROM paths then stop resolving — pass an
  absolute one.
- **Check the settings, don't assume them**: `EnableTestMode`,
  `Debug.ScriptWindow.AllowIoOsAccess`, `Debug.ScriptWindow.ScriptTimeout`,
  and `Nes.RamPowerOnState: AllZeros` to match `--ram-init zeros`. The file has a
  UTF-8 BOM — `json.load(..., encoding='utf-8-sig')` or it will not parse.

## Commit Messages

The subject answers **"what changed in the tree?"** — not "what was this about?",
and not "what did we find?". `git log --oneline` is a table of contents; a
reviewer who has never seen this project must be able to read it and know whether
a commit is worth their attention.

The sibling project at `~/Documents/Super Dodgeball Recomp/` is the worked
reference. Its subjects follow a shape worth copying:

```
play_record.sh: SDB_UNLIMITED, to choose which mods a capture runs with
play_record.sh: stop reading the frame count out of prose
margin_track.py: corr-aware shifts (cshift) + legacy-log fallback
Remove the `sdb_oam_has` filter: it was punching holes in revealed-band sprites
Widescreen: bound the margin by the game's own camera window ($E6AB)
Docs: the frames 808/812 cause, and the gate-8 trap that hides it
tas: fix five null state columns in the MesenCE harness
```

Four things every one of those does:

1. **Names a scope** — the file or subsystem: `play_record.sh:`, `tas:`,
   `Widescreen:`, `Docs:`, or the actual path.
2. **Names the artefact** where one exists: a file, function, flag, variable or
   register. `$E6AB`, `sdb_oam_has`, `SDB_UNLIMITED`, `cshift`.
3. **States the effect**, often as "so ..." or "it was ..." — why the change is
   worth a diff, not just what the code now looks like.
4. **Is self-contained.** No reference that only makes sense in this repo's own
   documents.

**Forbidden in a subject:**

- **A bare plan-item number.** "close plan item 4", "Correct item 1's seed
  figures". `docs/plan.md` is not read by whoever is reviewing the diff, and item
  numbers get renumbered. The sibling *does* cite them ("the seam doubling was
  plan item 15") — but only alongside a real subject, never as one.
- **A description of a test or an investigation.** "Co-simulate the second
  playthrough" says what was run, not what changed. If the only change was
  documentation, **say so** — `Docs:` — and put the finding in the body.
- **A conclusion.** "Save block 2 is the player position, and the game erases it"
  is a research finding. It belongs in the body, and in `docs/research.md`.

**The body is where findings go.** It should be able to carry the numbers, the
reasoning, and what was ruled out — the level of detail that made the subjects
worth fixing in the first place. Do not strip the body to compensate for a weak
subject.

**Before committing, read the subject as if you had never seen the repo, then
check it against `git show --numstat`.** If the subject does not describe the
files that changed, rewrite it. A docs-only commit must say `Docs:`.

## Verification & Testing

### Iterative Testing Procedure

After any `src/game.toml`, `src/cycle_seeds.txt` or `CMakeLists.txt` change:

1. **Rebuild**: `cmake --build build-cycle -j$(nproc)`. CMake re-runs codegen when
   `game.toml` changes, but **it does not watch `cycle_seeds.txt` on its own** — a
   seeds-only edit needs an explicit reconfigure first (the full command is in
   `build_and_run.sh`; the flags are ROM, GAME_CONFIG, HEADLESS=OFF,
   NESRECOMP_RECOMP_UI and SDL2_DIR). Each revision gets its own generated dir
   under `build-cycle/cycle-nes_game/`; a stale one is harmless and can be deleted.
   **A build that "finishes" in under a second after a seeds change has not
   regenerated anything** — that is the symptom, and `ls -la` on the generated
   dir is the check.
2. **Check the cycles/frame figure** in the run's summary line against 29,780 (§ "The cheap invariant check")
3. **Confirm no generated C was hand-edited** — `git status --short`
4. **Re-run the co-simulation gate** after anything that can change codegen. The
   seeded build's byte-identical frame log (§ "Native coverage") is the check.

**Known baselines** (both measured 2026-10-16):

- **Stock, no seeds**: boots, plays its intro, reaches the `CRYSTALIS` title
  screen with a `START / CONTINUE` menu by frame 2500; 29,779.7 cycles/frame;
  **5.9% native**.
- **Seeded** (current): identical, plus **100% native**, 9 interpreted ROM
  cycles, 5.36 MB binary. 4.9% faster over 10,000 frames; the seeded and unseeded
  frame logs are byte-identical.
- **Co-simulation, 60-frame boot**: CIRAM and OAM byte-exact, 14 RAM
  byte-differences in 60 frames (all `$01FA`), palette differing only at the four
  masked sprite mirrors. Unchanged by seeding.

### Engine-change procedure (submodule bumps)

Game checks cannot isolate engine regressions, so engine changes get **both** gates:

1. **Game gate**: the co-simulation diff described in `docs/plan.md` item 1, once it exists.
2. **Engine gate**: `python3 tools/blargg/run_blargg.py --tier cpu` — required, any flip blocks.

**Never run blargg without being asked.** It takes many minutes and it is
*upstream's* gate, not this project's: blargg tests the engine's CPU/PPU model
against blargg's test ROMs and says nothing about Crystalis. Running it "to be
safe", or as an automatic step of a submodule bump, is wasted time — the owner runs
it when they want to know the engine still passes.

### Verification approach (once the oracle exists)

**Co-simulation against MesenCE** is the primary method:

- Compare cycle state snapshots (`--frame-log`: RAM, CIRAM, palette indices, OAM) byte-exact against MesenCE per video-frame
- Compare screenshots tolerance-based for eyeballing only — **cross-renderer RGB never matches**, because palette emulation differs. State bytes decide.
- Mask the sprite palette entry-0 mirrors (`$3F10/$3F14/$3F18/$3F1C`): hardware mirrors them to the backdrop `$3F00` and the engine's model reads the stale bytes. Rendering is unaffected.
- Uninitialized CIRAM differs at power-on (`--ram-init` covers CPU RAM only); the game fills its nametables within a few frames. Boot-frame diffs are init modelling, not divergence.
- Join on **video-frame index**, never wall clock.

**C→x86→ROM comparison is unsound** — the recompiled C compiles to x86-64, making
assembly-level comparison to original 6502 code meaningless. No recompilation
project uses this approach.

**"Self-agreement is NOT accuracy"** — both sides can be identically wrong. That is
why a second, independent emulator is the oracle.

### 6502 disassembly (for analysis, not verification)

```bash
python3 tools/dis65.py "roms/Crystalis (USA, Europe).nes" 9123 8 <file-offset-of-that-address>
# args: ROM file, hex CPU addr, instruction count, file offset of addr
```

Official opcodes only, linear sweep (no resync after data). **Dependency-free on
purpose** — the venv has no working `capstone`/`py65`. System `python3` for
anything needing Pillow/numpy. Never mix the two interpreters.

File offset for a CPU address in banked PRG:

```
offset = 16 + (bank4k * 0x1000) + (cpu_addr - 0x8000)
```

where MMC3 gives 16 KB PRG slots R6 at `$8000` and R7 at `$C000` with the last
bank fixed at `$E000`, so the 4 KB bank index must be derived from the *currently
mapped* slot — confirm with the register writes before trusting an offset.

### Frame comparison pipeline (informational only)

```bash
# Reference frames with MesenCE
./tools/frame_gen/run_frames.sh "roms/Crystalis (USA, Europe).nes" 100 nes_reference

# Same frames from the cycle backend
./build_and_run.sh --frames 100 --shot-every 1 --screenshot cyc_shots/shot.png

# Compare
python3 tools/compare_frames.py --ref nes_reference --recomp cyc_shots --frames 100
```

Both sides convert to NES palette indices before comparing. The rename step
(the backend writes `shot_00000.png`, MesenCE writes `frame_0000.png`) is **not
optional** — the comparison silently reads zero frames without it and reports a
clean pass. Note the `--screenshot` literal-path trap above.

### MesenCE testrunner (Lua API — MesenCE 2.2.1)

The MesenCE 2.2.1 Lua API differs completely from older versions. **Never use
`emu.frame()`, `video.exportFrame()`, or `input.set()`** — these do not exist.
(`os.getenv` works and is used for script parametrization.)

Correct API:

- `emu.addEventCallback(func, emu.eventType.endFrame)` — register callback
- `emu.getScreenBuffer()` — returns table of RGB integers
- `emu.getScreenSize()` — returns `{width, height}`
- `emu.setInput(subport, port, table)` — set controller input
- `emu.stop()` — stops emulation
- **`emu.resume()` and `emu.reset()` crash with exit code 255** in `--testRunner` mode

When launched with `--testRunner rom.lua`, MesenCE runs frames automatically. The
Lua script only registers callbacks — do NOT call `emu.resume()` or `emu.step()`.

Required `settings.json` for headless operation:

- `EnableTestMode: true`
- `Debug.ScriptWindow.AllowIoOsAccess: true`
- `Debug.ScriptWindow.ScriptTimeout: 60`
- `Debugger.BreakOnCpuCrash: false`
- `Nes.RamPowerOnState: 1` (AllZeros), `Nes.RandomizeMapperPowerOnState: false`, `Nes.RandomizeCpuPpuAlignment: false`
- **Remove `mesen.lock`** from the Mesen directory before running

**MesenCE reads `settings.json` from the directory its binary sits in — NOT from
`$HOME`.** Overriding `HOME` does nothing and the real user config is silently
used instead. The sandbox must own the *executable*: copy `Mesen` + `MesenCore.so`
+ `lib*.so` + `settings.json` into a temp dir and run that copy.

Two more traps in the same script, both of which look like "Mesen produced nothing":

- **`xvfb-run` word-splits the program path.** It execs via `sh -c`, so a path
  containing spaces (this repo's own path has one) breaks *even when quoted*.
  `cd` into the sandbox and run `./Mesen`.
- **After `cd`, relative ROM paths stop resolving.** Pass an absolute ROM path.

Also: `PpuExtraScanlinesBeforeNmi` exists under **both** `Nes` and `Snes` in the
shipped settings. A naive `grep` matches whichever comes first and reports the
wrong console's value — read it back with a JSON parser scoped to the section.

## RetroPortingToolKit Rules

Reference: https://github.com/RetroPortingToolKit/RetroPortingToolkit.com/tree/main/data/docs

### House Invariants (from 05_agents/02_house-invariants)

1. **No stubs** — Never create stub functions that return default values
2. **Fix the tool, not generated code** — If generated code is wrong, fix the recompiler or game.toml config
3. **Find first divergence** — When a port breaks, find the FIRST frame where it differs from the oracle
4. **Classify the layer** — Is the divergence in codegen, runner, config, or game logic?
5. **Fix the source** — Fix the root cause, not the symptom
6. **Dispatch misses are blocking** — Every `call_by_address` target must be a recompiled function
7. **Never edit generated/ directly** — Always regenerate via NESRecomp
8. **Align on hardware events** — Prefer VBlank, DMA completion, timer overflow over frame numbers
9. **Use always-on traces** — Ring buffers recording before the bug happened
10. **Unknown is allowed** — Guessing is worse than saying "unknown"

### Verification Rituals (from 05_agents/03-verification-rituals)

- Dispatch misses must be zero
- Co-sim must match (RAM state at checkpoints)
- Frame hashes must match
- A green build is weak evidence — a green test suite is stronger
- Use hardware events, not frame numbers
- **Prove the harness can see the effect first** — a negative result from a tool never tested against a known positive is not a negative result

### Failure Modes (from 05_agents/04-failure-modes)

1. **Stubbing** — Creating fake functions instead of fixing the real issue
2. **Wrong fix** — Fixing the symptom, not the cause
3. **Ignoring first divergence** — Not finding the first frame where things break
4. **Overfitting** — Making changes that work for one frame but break others
5. **Config blindness** — Not checking game.toml for missing directives
6. **Generated code editing** — Editing generated/ files directly (they get overwritten)
7. **Submodule staleness** — Not keeping the nesrecomp submodule up to date
8. **Bank switching bugs** — Overriding the mapper's bank-switch with a wrong dispatch override
9. **NMI handler issues** — Calling RTI-based functions as C functions
10. **Input not wired** — Not connecting host input to game controller reads
11. **The wrong layer** — A change in the right layer for the wrong reason

### What "done" means

Booting is not done. The checklist: file identity works · title screen renders ·
input works · gameplay reachable · saves/loads work · audio behaves · menus work ·
dispatch misses resolved · **compared against a reference**. This project is at
the third-and-a-halfth of that list.

## Configuration Files & Locations

| Path | Purpose |
|------|---------|
| `CMakeLists.txt` | Game project (root). Wraps the submodule's `runner/cyc/project.cmake` and adds `CXX` + `MODS` + `GAME_ID` + `HOST_EXTRAS`, which that file cannot express |
| `src/game.toml` | Recompiler config. Currently the display `name` only, with a comment recording why every other key is absent |
| `src/crys_host_extras.c` | **The only game-specific C in the tree.** The overscan crop (`present`), the `--record-input` recorder, the `CRYS_TRACE` scroll diagnostic (levels 1/2/3) |
| `mods/packages/crystalis.overscan-crop/1.0.0/` | The overscan crop package. Feature `crop-overscan`, `default_enabled = false`, no options — the 248×222 rectangle is measured, not a preference |
| `tools/overscan_crop.py` | Locates the box the game draws inside and reports the crop; also compares two frames through one. The record behind § "Display mods" |
| `tools/play_record.sh` | Play in a window, record the session as a replayable vector **and pin the machine with a save state**. Writes its own window config per run, snapshots the mod catalog, and puts both on every replay command it prints |
| `tools/state/` | `state_anchor.py` takes save states out of a running window over the host's TCP debug server; `state_check.py` asks whether a replay loaded from one came back to the same machine. Carries its own README. The record behind research §16 |
| `roms/Crystalis (USA, Europe).nes` | The ROM (gitignored). Payload CRC32 `bbe393db`, SHA-1 `b96979921e09a1037a3de17d86f88a119d1a495a` |
| `docs/research.md` | Measurements, each with the command that produced it |
| `docs/plan.md` | The open-items list, in priority order |
| `patches/` | Active engine patches applied by `setup.sh` (**one**: `001-frame-state-capture`); `active-patches.md` is the record |
| `external/nesrecomp/` | Pinned engine submodule; **the tree is expected to be dirty** — one active patch, applied by `setup.sh` |
| `external/recomp-ui/` | Pinned launcher + in-game menu — never edit in place, never commit in it |
| `external/mesence/` | MesenCE oracle (gitignored, fetched at setup) |
| `external/nes-test-roms/` | blargg suite (gitignored, via `setup.sh` or `tools/blargg/run_blargg.py --fetch`) |
| `tools/tas/` | The co-simulation harness: `run_tas.py`, `diff_tas.py`, `cycframe.py`, the `.tas.json` converters |
| `tools/frame_gen/` | MesenCE frame export + the oracle Lua probes |
| `tools/compare_frames.py` | Palette-index frame comparison. Informational only; its palette table must track `g_nes_palette` in the engine |
| `venv/` | The interpreter for everything in `tools/` — Pillow + numpy. **Never mix it with system `python3`** |
| `tas/vectors/` | Recorded input vectors. `crys_boot.input` is a diagnostic probe; **`crys_playthrough.input` is the real 2,895-frame played session and is tracked**, because research §6 is not reproducible without it (both `tmp/` and `tas/*.tas.json` are gitignored) |
| `build-cycle/` | Cycle backend build (gitignored) |
| `build-cycle/config.ini` | Launcher settings and bindings; delete to restore defaults. **`play_record.sh` no longer reads or requires it** — it writes the capture's own config from scratch, so a capture is not a function of whatever the launcher last saved here |
| `pyproject.toml` | Python config, plus `[tool.blargg]` defaults for the harness |
| `tmp/` | Scratch. Per-investigation subfolders only. Nothing a reproduction depends on |

## Keybinds

- Player 1: A=Z, B=X, Select=\, Start=Return, Up=Up, Down=Down, Left=Left, Right=Right
- Gamepad 1: A=a,b; B=x,y; Select=back; Start=start; Up/Down/Left/Right=d-pad

## MesenCE Lua API Quick Reference

### Memory

- `emu.read(addr, memType, debug)` / `emu.write(addr, value, memType)` / `emu.read16` / `emu.write16` / `emu.read32` / `emu.write32`
- `emu.convertAddress(addr, memType)` — live CHR/PRG bank mapping
- `emu.getMemorySize(memType)`

**Prefer the `*Debug` memory types** (`nesDebug`, `nesPpuDebug`). Plain reads have
side effects: reading `$2002` clears the status latch, reading `$4016` advances the
shift register.

### CPU

- `emu.getCpuState(cpuType)` / `emu.setCpuState(state, cpuType)`
- `emu.getCpuCycleCount()` / `emu.getMasterClock()`

### Events/Callbacks

- `emu.addEventCallback(func, eventType)` / `emu.removeEventCallback(ref, eventType)`
- `emu.addMemoryCallback(func, callbackType, addr1, addr2, cpuType, memType)` — memory watch/breakpoint; the who-wrote-this-address probe
- **CDL tables are 0-indexed in a 1-indexed language.**

### Video

- `emu.getScreenSize()` / `emu.getScreenBuffer()` / `emu.getPixel(x, y)`
- `emu.takeScreenshot(path)`

### Input

- `emu.setInput(buttons, port, subport)` — **only safe in `emu.eventType.inputPolled`**
- `emu.getInput(port, subport)`

### State

- `emu.getState()` / `emu.setState(state)` / `emu.createSavestate(path)` / `emu.loadSavestate(path)`
- `emu.reset()` — **crashes in `--testrunner` mode (exit 255)**
- `emu.resume()` — **crashes in `--testrunner` mode (exit 255)**
- `emu.stop(reason)` / `emu.breakExecution()` / `emu.step(stepType)`
- `createSavestate` only works inside `exec` callbacks

### Debug

- `emu.getCdlData(memType)` / `emu.getAccessCounters()` / `emu.resetAccessCounters()` / `emu.getRomInfo()`

### Event Types

`emu.eventType.inputPolled` (the only safe point for `setInput`) · `startFrame` ·
`endFrame` · `Nmi` · `Irq` · `Reset` · `StateLoaded` · `StateSaved` ·
`CodeBreak` · `HaltStarted` · `HaltEnded`

### Memory Types (NES)

`nesInternalRam` (`$0000-$07FF`) · `nesPrgRom` · `nesChrRom` ·
`nesNametableRam` (`$2000-$2FFF`) · `nesPaletteRam` · `nesSpriteRam` (OAM,
`$0000-$00FF`) · `nesSecondarySpriteRam`

### CPU Types

`emu.cpuType.nes`

### Settings for Headless

`EnableTestMode: true` · `Debug.ScriptWindow.AllowIoOsAccess: true` ·
`Debug.ScriptWindow.ScriptTimeout: 60` · `Nes.RamPowerOnState: 1` ·
`Nes.RandomizeMapperPowerOnState: false` · `Nes.RandomizeCpuPpuAlignment: false` ·
remove `mesen.lock`

**`settings.json` sits beside the binary, not in `$HOME`.** See the MesenCE
section above.

### Logs

**`--testRunner` stdout carries no logs.** Everything a script produces must be
written to a file via `io.open`, or captured by `emu.takeScreenshot`.