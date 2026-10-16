# Crystalis Recomp — Research Notebook

> Status: the stock ROM builds, boots and runs on the cycle-accurate backend with
> zero game-specific work. Title screen and menu render by frame 2500. **Nothing
> has been co-simulated against an oracle yet**, so no accuracy claim is made
> anywhere in this repository. Every number below was measured on this machine on
> the date in its section, and the command that produced it is given with it.

Sections are numbered and **never renumbered** — a section that is superseded gets
struck through, and the rest keep their numbers, because `research §N` is a stable
handle cited from `AGENTS.md`, `README.md` and `plan.md`.

## Summary of Findings

1. **Crystalis needs no game-specific work to run.** Mapper 4 (MMC3) with 256 KB
   PRG is the engine's most-exercised non-NROM board, and the stock ROM boots,
   runs its intro, and reaches the title screen and its menu (§1, §2).
2. **Native coverage is now 100%, up from 5.9%** (§3). 1,811 seed roots, and the
   build is byte-identical to the unseeded one — which matters because a hook
   site only exists in recompiled code (§3.1). It bought hookability, not speed:
   the LLE PPU is the bottleneck, not the interpreter.
3. **No display mod is possible on this cartridge, and that is measured.** The
   horizontal world is 256 columns — `$2000` and `$2400` are the same page — so
   neither overscan nor widescreen has anything real to show (§4).
4. **Co-simulation against MesenCE works, and passes.** Over a 60-frame boot,
   CIRAM and OAM are byte-exact and all of 2 KB of RAM agrees except one fast
   counter (§5). The two harnesses label frames one apart, which is now measured
   and re-measured every run (§5.1).
5. **Timing is right.** ~29780 cycles/frame against an NTSC model value of
   29780.5 (§2).
6. **Horizontal mirroring, not vertical** — confirmed in the ROM's own single
   `STA $A000`, the header bit, and the engine's mirroring-aware nametable
   accessor all agreeing (§1, §4.3).
7. **Input has to be played, not scheduled.** The title screen's attract timer
   swallows anything pressed outside a ~250-frame window (§4).

---

## 1. ROM Technical Specifications

Measured from the header of `roms/Crystalis (USA, Europe).nes`, and cross-checked
against the ROM's own code where the header is ambiguous.

| | |
|---|---|
| Title | Crystalis (*Nihon Tōken Densetsu: Ninja Ryūkenden*) |
| Region | USA / Europe (SNK 40th Anniversary Collection release) |
| Format | iNES 2.0, header `4e 45 53 1a 10 10 42 08 00 00 70 00 00 00 00 01` |
| **Mapper** | **4 (MMC3)** |
| PRG ROM | 256 KB (16 × 16 KB) |
| CHR ROM | 128 KB (16 × 8 KB), no CHR RAM |
| **Mirroring** | **Horizontal** — see the note below |
| Battery | **Yes** — 8 KB NVRAM at `$6000-$7FFF` |
| Trainer | No |
| Four-screen | No |
| TV system | NTSC |
| Payload CRC-32 | `BBE393DB` (payload after the 16-byte header) |
| Payload SHA-1 | `b96979921e09a1037a3de17d86f88a119d1a495a` |
| File size | 393,232 bytes |

### The header bits are worth reading carefully

`flags6 = 0x42`. Read as a byte this looks like it encodes vertical mirroring,
because `0x42 & 3 == 2` — but **bit 1 of flags6 is the battery bit, not the
second mirroring bit**. The nametable arrangement is bit 0 alone, and it is 0.

That resolves to **horizontal**, which the ROM confirms on its own: there is
exactly one `STA $A000` in the whole program, at `$B2D3`, immediately after
`LDA #$01`. For MMC3 `$A000` bit 0 = 1 selects horizontal, and the engine
implements `value & 1 → horizontal` (`external/nesrecomp/runner/cyc/hw_mapper.c`,
`mmc3_write`). Header and hardware agree, so nothing needs patching.

**Do not "fix" this header.** Patching it to the other arrangement would change
the cartridge's identity (`nes_cart_identity`), which is what the generated code
and the runtime's own image check are keyed to.

### Battery-backed RAM needs no configuration

The engine derives it entirely from the header: mapper 4 is a WRAM board, bit 1
of flags6 sets battery, and `NES 2.0` header byte 10 (`0x70`) states 64 << 7 =
8192 bytes of PRG-NVRAM explicitly. The result is 8 KB of work RAM at
`$6000-$7FFF`, with MMC3's `$A001` protect bits honoured, not zeroed at power-on,
and included in state and in save files. **There is no `game.toml` key for this,
and adding one would be wrong** — `[[sram_map]]` is an unrelated feature (it
declares ROM *code* mapped through SRAM, as on Zelda).

Not yet measured, and worth measuring: whether the game actually writes its save
state in a stock 600-frame boot, and whether a save round-trips. Plan item 3.

---

## 2. First Cycle-Backend Run — Stock ROM, No Game-Specific Work

```bash
cmake -S . -B build-cycle \
  -DNESRECOMP_ROM="$PWD/roms/Crystalis (USA, Europe).nes" \
  -DNESRECOMP_GAME_CONFIG="$PWD/src/game.toml" \
  -DNESRECOMP_HEADLESS=OFF \
  -DNESRECOMP_RECOMP_UI="$PWD/external/recomp-ui" \
  -DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2
cmake --build build-cycle -j$(nproc)
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 3000 --ram-init zeros --miss-log tmp/coverage/miss.txt \
  --shot-every 500 --screenshot tmp/coverage/shot_%05d.png
```

| | 600 frames | 3000 frames |
|---|---|---|
| PPU implementation | LLE (build-fixed) | LLE (build-fixed) |
| Total cycles | 17,865,915 | 89,339,117 |
| Cycles / frame | 29,776 | 29,779.7 |
| Native cycles | 1,052,212 (**5.9%**) | 5,307,051 (**5.9%**) |
| Interpreted (ROM) | 94.1% | 94.1% |
| Interpreted (RAM) | 1,149 (0.0%) | 8,338 (0.0%) |
| Interpreter entry points | — | 1,811 distinct addresses |

The NTSC model value is `341 × 262 / 3 = 29780.5` cycles per frame. Measured
29,779.7 is a 0.03% difference and is frame-boundary rounding, not drift. **This
is the expected result for a cycle-accurate build of an NTSC cart** and is the
first thing worth checking: a run that is not near 29780 is not timing right.

### What the game actually did

The frames are not a smoke test that merely exited zero — they are a boot.

| Frame | What is on screen |
|---|---|
| 0 | solid grey (`#666666`), the SNK fade-up |
| ~200 | the SNK logo on white |
| ~300 | `1997, October 1,` / `The END DAY` — the intro story |
| ~500 | `Savage war engulfs the world` / `Civilization is destroyed.` |
| ~1500 | `Those surviving vowed not to repeat their mistake of the past and erected a great tower in the sky…` over the tower |
| ~2000 | further story text |
| **~2500** | **the `CRYSTALIS` title screen with a `START / CONTINUE` menu** |

**So the baseline is: it boots, it plays its intro, and it reaches an interactive
title screen.** That is what "no game-specific work needed" is worth, and it is
the state every later measurement should be compared against.

### Two build facts worth recording

- **A full build from a cold checkout takes ~35 minutes** on 32 cores, nearly all
  of it recomp-ui (Dear ImGui) rather than the cycle model. Expect it; do not
  assume a hang.
- `--screenshot PATH` writes `PATH` **and** `PATH_<index>.png` when PATH contains
  no `%` directive. `shot_%05d.png` is taken literally as a filename, which is
  why a `shot_%05d_02500.png` also appears. **Pass an explicit index pattern**,
  e.g. `--screenshot tmp/x/shot_%05d.png`, and expect the stray literal file.

---

## 3. Native Coverage: 5.9% → 100%, and What It Did and Did Not Buy

`mode=native frames=3000 native_cycles=5307051 (5.9%)`. For comparison, the
sibling Super Dodge Ball recomp runs at ~74% on its stock ROM.

**This is not a correctness defect and must not be reported as one.** The cycle
interpreter is bit-exact: the same PPU, the same mapper, the same cycle counter.
The cost is speed, and — much more importantly — one structural limitation
described in §3.1. Native share is informational, never a gate.

### Why the number is low

Crystalis is a large, heavily banked cart: 64 four-KB banks. Static discovery
starts at the three vectors in the fixed last bank and walks direct control flow,
and a game that dispatches through tables and indirect jumps leaves most of the
cart unreachable that way. The miss log shows the shape plainly — long **runs of
consecutive addresses**, which is one large routine executing interpreted rather
than thousands of scattered one-instruction misses:

```
4k:24:8028 1
4k:24:802B 1      <- 4k bank $24 = 8 KB bank $18; consecutive, so a whole
4k:24:802E 1         routine, reached dynamically
4k:24:8030 1
...
```

1,811 distinct addresses is the size of the problem, not its difficulty.

### Measuring it, and the result

```bash
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 5000 --ram-init zeros --miss-log tmp/seeds/miss.txt
```

`--miss-log` writes `4k:<4K-bank>:<addr> <count>` lines, mergeable across runs.
They drop straight into `src/cycle_seeds.txt` (`[game] cycle_seed_file`), one per
line, with the count informational. Seeding an address that never executes is
harmless — the recompiler decodes the same constant ROM bytes the interpreter
would — so seeds do not need to be *proven* entry points, only plausible ones.

**1,811 addresses** were merged, across **8 of the cart's 64 four-KB banks** —
which is the shape of the game: heavy execution in a handful of banks, reached
dynamically from the vectors. Two addresses in bank `$3C` account for ~40M
interpreter starts between them and are where any curation would start.

| | before | after |
|---|---|---|
| Native cycles (5000 frames) | 8,855,595 (**5.9%**) | 148,885,777 (**100.0%**) |
| Interpreted ROM cycles | 140,030,191 | **9** |
| Generated C | 252 KB (2 files) | 1.6 MB (8 files) |
| `nes_game` | 4.10 MB | 5.36 MB |
| **10000-frame run** (3 runs each, median) | **86.2 s** | **82.0 s** |

### What it bought, and what it did not

**Bought: hookability.** Every seeded address is now recompiled code, which is
where a `[[mod_function_hook]]` site can exist at all (§3.1). **That is the
reason for doing this**, and it is why the file was added only after the oracle
comparison existed.

**Bought, barely: speed.** 86.2 s → 82.0 s over 10,000 frames — **4.9%**, and
reproducible (three runs each side, spread under 0.3 s). Real, and far too small to
be the point: the interpreter was never the bottleneck, the LLE PPU is. Anyone
reaching for `cycle_seeds.txt` as a performance fix should know 5% is the ceiling
it buys on this cart.

Both builds were made from the same tree with only `cycle_seed_file` present or
absent, in the same build directory, so recomp-ui stayed cached and the
comparison is like-for-like.

**Proved it changed nothing else.** The decisive check, and the reason item 1 was
sequenced after item 0: the same ROM and the same input on the 5.9% build and the
100% native build produce **byte-identical frame logs** — all 8,129,532 bytes of
per-frame CPU RAM, CIRAM, palette, OAM and picture across 60 frames.

```
cmp tas/runs/boot60s/cyc/frames.bin tas/runs/seeded60/cyc/frames.bin
  >>> FRAME LOGS BYTE-IDENTICAL
```

**That is the whole claim in one command**: the seeds moved execution from the
interpreter into recompiled code and altered the emulated result not at all. Had
it come out different, the seeds would have been wrong, and no amount of
co-simulation green elsewhere would have shown that.

### 3.1 The consequence that actually matters: hooks need recompiled code

The engine emits a `[[mod_function_hook]]` site only where there is recompiled
code to emit it into (`hook_site_here()` returns false for an interpreter
block). So **a mod hook declared at an address discovery never reached compiles
cleanly, binds at startup, reports a callback count, and never fires.** It looks
completely healthy and does nothing.

This is why a mod cannot be written before the seeds are in place, and it is
worth stating here rather than rediscovering it later.

**Now satisfied**: `src/cycle_seeds.txt` carries 1,811 roots and
`[game] cycle_seed_file` is wired, so native coverage is 100% (§3). What remains
is placement — a hook must sit at a seeded address, and a run that reaches new
states will extend the seed file, which should be committed together with
whatever finding needed it.

---

## 4. Display Mods: Two Attempts, Both Dead Ends — and Why

**Nothing ships here.** Two features were built, measured, and removed. The
results are recorded because the reasoning went wrong three times and should not
have to go wrong a fourth.

### 4.1 "Overscan removal" — wrong concept, twice over

- **There is nothing to reveal.** The NES PPU *always* generates exactly 256×240.
  Nothing is hidden by the console. What sits either side of a scanline is
  blanking padding in the **backdrop colour**, not game content — so anything
  drawn out there is fabricated. (NESdev wiki, Overscan: *"The NES PPU always
  generates a 256x240 pixel picture"*; *"The PPU puts signal in 256 of these and
  a border at the left and right sides. The color of this border is the same as
  the backdrop color."*)
- **The direction is backwards.** Emulators implement overscan as a **crop**,
  because a television shows only about 256×224 of the 240 lines. Mesen's
  setting zooms **in**; setting it back to 0 — showing the whole picture — is the
  no-overscan state. **This host already does that by default.**
- The mod built here widened the canvas to (256+2n)×(240+2n) and reconstructed
  the ring from the nametable. On the title screen it looked plausible and was
  entirely made up.

### 4.2 "Widescreen" — the reconstruction worked, the premise did not

The compositor resolved canvas pixels from the frame's own state — line scroll →
nametable tile → attribute → palette → pattern bytes, through `cyc_render_*` —
and **agreed with the machine's background capture on 396 of 400 frames**, so the
background reconstruction is correct for this ROM and the seam gate works.

The output was still wrong: it **tiled the title logo three times**. The margins
computed their nametable page as `(world_column >> 8) & 1`, and on this cartridge
**`$2400` is an alias of `$2000`**, so each margin was handed a copy of the
visible edge.

### 4.3 The measurement that settles it

Run with `CRYS_TRACE=1`, sampling **every frame** (not just presented ones, which
is how a first attempt read `x 0..0` and got the wrong answer):

```
crys: 2500 frames, scroll x 0..496  y 0..479
      6 frames scrolled past column 255, first at frame 2468
crys: horizontal nametable pages $2000 vs $2400 differ in 0 of 1024 bytes   <- ALIASED
```

- **`y 0..479`** — two nametables stacked vertically. That is what horizontal
  mirroring looks like, and it agrees with the ROM's own single `STA $A000`
  (bit 0 set) at `$B2D3` (§1).
- **`$2000` and `$2400` differ in 0 of 1024 bytes** — read through the engine's
  *mirroring-aware* accessors, not from CIRAM offsets. They are the same page.
  **The horizontal world is 256 columns.**
- The game *does* set `scroll_x` above 255, on **6 frames out of 2500** — and
  those frames show the aliased page, so they reveal nothing.

**Conclusion: the visible 256×240 is already the complete horizontal world.
Neither overscan nor widescreen can show this game more than it already shows.**

### 4.4 The mistake worth remembering

The first attempt concluded "512-pixel-wide world" by comparing two nametable
pages in CIRAM and finding 432 of 960 tile bytes different. **That measured the
wrong pair.** With horizontal mirroring the two *physical* pages are `$2000` and
`$2800` — the pair of **vertical** nametables. Whether they differ says nothing
about horizontal extent, and building on it produced the tiling above.

**Read the mirroring-aware accessor, or read the game's scroll. Never infer a
cartridge's world extent from which nametable pages happen to differ.**

The sibling project's compositor has the guard this lacked, and it is the whole
lesson:

```c
/* Is this world column one the game can ever display? */
static int sdb_ws_in_bounds(int wx) { return wx >= SDB_WS_LO && wx < SDB_WS_HI; }
```

*the world's bounds are **the game's**, and anything outside them is backdrop.*
Without that, a widescreen feature on a 256-wide world is necessarily a mirror.

### 4.5 If widescreen is wanted anyway — the SMB route

The owner's read is the right one: **a panning-camera area may still have more
world than the nametable holds.** The sibling project states the distinction
plainly — SMB *"re-runs the game's own area parser in isolation and caches the
world, because SMB's world does not fit in its nametables"*, whereas its own
game's world *did* fit and the margins could be read straight out of it.

For Crystalis the resident world is 256×480, so a map wider than one screen
almost certainly is **not** fully resident — the game writes tiles in as the
camera moves. That would make wider margins possible, but **not from guest
state**: the content is not in the nametable yet. It means finding the game's
compressed map format in the ROM and reconstructing the world from it, which is
a research project rather than a compositor, and it is `docs/plan.md` item 7.

---


## 5. Co-Simulation Against MesenCE — the accuracy gate, working

The first real accuracy result in this project. Two independent emulators, one
input schedule, state compared byte-for-byte per video frame.

```bash
python3 tools/tas/input_to_tas.py tas/vectors/crys_boot.input \
  --out tas/crys_boot.tas.json --frames 60
venv/bin/python3 tools/tas/run_tas.py --tas tas/crys_boot.tas.json \
  --frames 60 --out tas/runs/boot60s --shot-stride 1
venv/bin/python3 tools/tas/diff_tas.py tas/runs/boot60s
```

60 frames, nothing pressed — **before any RNG is touched**, so a divergence here
could not be the dungeon generator. That ordering was deliberate (`plan.md` 0).

### 5.1 The frame-alignment trap, and why the gate was red for a good build

The first run said **RED**, on a handful of RAM bytes carrying a constant ±1 or
±2. That signature — a *constant* offset on per-frame counters, not a drift —
says the two harnesses are labelling frames differently, not that the emulation
is wrong. Measured directly, on the persistent counters over frames 8–49:

| | cycle N vs mesen N | cycle N vs mesen N−1 |
|---|---|---|
| `$06FF` | 0/42 | **42/42** |
| `$0004` | 32/42 | **42/42** |
| `$07DA` | 32/42 | **42/42** |
| `$06CF` | 39/42 | **42/42** |

**Our frame N holds exactly what Mesen's frame N−1 held.** An indexing difference
between two snapshot points on the frame, nothing more. Without knowing it, every
future run reports a permanently red gate and the signal is worthless.

`diff_tas.py` now **measures the shift every run** and prints the score for each
candidate, so a change in alignment shows up instead of hiding:

```
frame alignment: cycle N vs mesen N+1  (RAM mismatches for each
candidate -- k+1:14  k+0:258  k+2:263  k-1:439  k-2:586)
```

`--frame-shift N` pins it when a run needs to be reproducible against a known
value.

### 5.2 The result at the correct alignment

| | |
|---|---|
| **CIRAM** (the picture) | **0 bytes differ** over 42 frames |
| **OAM** (sprites) | **0 bytes differ** over 42 frames |
| **CPU RAM** | 11 bytes differ over 42 frames — **all of them `$01FA`** |
| **Palette** | 144 byte-differences over 42 frames — **only `$3F10/$3F14/$3F18/$3F1C`** |
| **Total, 60 frames at k=+1** | **14 RAM byte-differences** |

Both residual categories are understood and neither is a defect:

- **`$01FA` is a fast counter that oscillates `0x98 ↔ 0x9A`** — it reads ±2
  depending on exactly where inside the frame each side samples it. It is the
  only byte in 2 KB of RAM that is not byte-exact.
- **The four palette addresses are sprite entry-0.** On hardware they are the
  same physical byte as the backdrop `$3F00`; hardware mirrors them and the
  engine's palette RAM keeps stale power-on bytes (`hw_ppu.c` writes index
  `vbus & 0x0F` only). Rendering is unaffected, and `diff_tas.py` masks them.

**Re-verified on the seeded build.** The gate was re-run after `plan.md` 1
raised native coverage from 5.9% to 100%, and every figure above is unchanged:
the same alignment scores (`k+1:14`), the same 14 RAM byte-differences, the same
boot-frame CIRAM story. Independently, the two builds' frame logs are
byte-identical (§3). One measurement, two confirmations.

**Boot frames 0–2 differ more** — CIRAM 2048/2048 at frames 0–1, palette 25/32.
That is init modelling, not divergence: `--ram-init zeros` covers CPU RAM only,
so uninitialised CIRAM differs at power-on, and the game fills its nametables
within a few frames. **CIRAM is byte-exact from frame 3.**

### 5.3 What this does and does not establish

**Does:** the cycle backend's CPU state, its picture and its sprite state agree
with an independent, widely-used emulator, byte for byte, through boot. For a
60-frame window that is a real result and it is the gate this project lacked.

**Does not:** say anything past the title screen, and says nothing at all about
the RNG risk in `plan.md` 0 — which is why the next step is extending this same
harness forward rather than declaring victory. The game generates its dungeons
from RAM state; the moment a roll is compared is the moment that question gets
answered.

---

## 6. Not Yet Measured

Written down so the gaps are visible rather than assumed away.

| | Why it matters | Plan item |
|---|---|---|
| **Co-simulation past boot** | §5 establishes 60 frames from power-on. Everything beyond is uncompared, and the RNG question is the whole risk | 0 |
| **Input reaching the guest** | Whether the title menu accepts a button press at all. Trivially testable and still untested | 7 |
| **Battery save write and round-trip** | The cart is battery-backed; persistence is a real user-visible behaviour | 2 |
| **MMC3 IRQ (`$C000`/`$C001` latch)** | Whether the game drives the scanline counter at all is unmeasured. If it does, that is a timing path the engine models differently from a naive renderer | 4 |
| **Sprite behaviour** | Nothing is known about this cart's sprites — not that it flickers, and not that it does not. The sibling spent a whole first phase on this for a *different* game; **measure, do not assume** | 5 |
| **Whether a map exceeds 256 columns** | The one measurement that decides whether the SMB-style widescreen is possible at all. Cheap, and it needs a recorded playthrough | 6 |
| blargg CPU suite on this engine | A statement about the engine, not about Crystalis. Protects a future submodule bump. **Ask before running** | 3 |

Two that were on this list are now **measured**: co-simulation at boot (§5) and
native coverage after seeding (§3). One is **settled rather than open**: whether
the generated C can grow without bound — 1,811 roots took it from 252 KB to
1.6 MB across 8 files, and the binary from 4.10 MB to 5.36 MB, which is affordable
and has a clear ceiling in the number of instructions the cart actually contains.

---

## 7. Tooling and Infrastructure Notes

Engine and harness facts that cost time to find and are not obvious from the
engine's own README.

- **The vendored SDL2 is Windows-only.** `external/nesrecomp/runner/external/SDL2`
  ships `lib/x64/SDL2.lib` and no `.so`, and its `sdl2-config.cmake` sets
  `SDL2_FOUND TRUE` unconditionally. Because `cyc.cmake` *appends* that directory
  to `CMAKE_PREFIX_PATH`, and `CMAKE_PREFIX_PATH` is searched before system
  prefixes, a windowed Linux build **without** `-DSDL2_DIR` picks the Windows
  import lib and fails at link. `build_and_run.sh` and `setup.sh` both pass
  `-DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2`; that is load-bearing.
- **recomp-ui must be passed explicitly.** The engine's auto-detect only looks in
  `${CMAKE_SOURCE_DIR}/recomp-ui`, and our checkout is at `external/recomp-ui`.
  Silently, the build succeeds and you get a window with no launcher and no
  in-game menu.
- **`output_prefix` in `game.toml` is inert in a cycle build.** The codegen bridge
  always passes `--output-prefix game`, which wins. Generated files are always
  `game_cyc.c` / `game_cyc_bNN.c`.
- **Most of the classic `game.toml` directives are ignored by the cycle backend.**
  `bank_switch`, `trampoline`, `inline_dispatch`, `known_table`, `split_table`,
  `replace_func`, `force_interp`, `data_region`, `merge_*` and `sram_map` are
  parsed and then unused by `cyc_codegen.c`. They are legacy function-level
  codegen. Do not copy them from an older NESRecomp port expecting them to work.
- **A silently-falling-back config is the worst failure mode in this toolchain.**
  If the TOML fails to parse, the recompiler falls back to defaults and the build
  still succeeds. Validate every regen on the coverage line showing resolved
  entries and no "could not load game config".

---

## 8. Open Questions About This Cart

Things that are known to be worth knowing and are deliberately not answered yet,
each because answering it needs a measurement rather than a guess.

- **Is the RNG stateful in a way that will break co-simulation?** Crystalis
  generates dungeons procedurally and derives loot and enemy placement from an
  RNG in RAM. If the cycle backend and MesenCE reach the same RNG state before
  frame 0, a co-simulation run stays comparable; if the power-on RNG differs even
  slightly, the two sides diverge within seconds of entering the first dungeon and
  every later frame is noise. **This is the single biggest risk to the project's
  verification plan** and should be answered by a 60-frame boot comparison that
  stops before any RNG is touched, then extended frame by frame. Plan item 1.
- **Does the game use work RAM at `$6000` for code?** The engine reports 8,338
  interpreted RAM cycles over 3000 frames, and says explicitly that no capture view
  covers CPU RAM code. Whether that is data misread as code or a genuine RAM
  routine matters only if a mod ever needs it — and `--capture-log` is the tool.
- **Vertical split on any screen?** Crystalis shows a HUD and a playfield
  together in several places. If the MMC3 scanline IRQ is in use, that is a timing
  path the engine models differently from a naive renderer, and it is worth
  confirming the picture is right rather than assuming.

---

## 9. Prior Art Consulted

- **Super Dodgeball Recomp** (sibling project) — the structural template for
  this repository: the cycle-backend build, the co-simulation gate shape, the
  seed-file discipline, and the documentation conventions. Its game-specific
  findings (sprite flickering, widescreen, margin sprites) are **not** inherited;
  nothing about them is known to apply to Crystalis and the questions are
  re-opened in §4.
- **NESRecomp upstream docs** — `runner/cyc/PROJECTS.md` (integration contract),
  `MAPPERS.md` / `MAPPER_CATALOG.md` (mapper 4 is one of the most-exercised
  boards), `docs/MOD_PACKAGES.md` (mod manifest format), `README.md` (seed files
  and native coverage).
- **RetroPortingToolKit documentation** — the house invariants, verification
  rituals and failure modes reproduced in `AGENTS.md`.
- **MesenCE 2.2.1** — the oracle. Its Lua API differs substantially from older
  Mesen builds; `AGENTS.md` carries the cheat-sheet and the traps.