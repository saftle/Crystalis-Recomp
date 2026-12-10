# Crystalis Recomp — Research Notebook

> Status: the stock ROM builds, boots and runs on the cycle-accurate backend.
> Two full played sessions have been co-simulated against MesenCE and pass on
> the picture (§5, §6, §10); the byte state diverges progressively in both,
> every class understood and none of it visible. Two display mods ship (the
> overscan crop, §4, and widescreen, `widescreen.md` §23), both off by
> default. Every number below was measured on this machine on the date in
> its section, and the command that produced it is given with it.

Sections are numbered and **never renumbered** — a section that is superseded gets
struck through, and the rest keep their numbers, because `research §N` is a stable
handle cited from `AGENTS.md`, `README.md` and `plan.md`. §§20–23 live in
[`widescreen.md`](widescreen.md) since the split; stubs at the end of this
file preserve the numbers. This file is the measurement record: it says
what was true when measured, including superseded designs. Current-state
summaries live in `AGENTS.md`, `docs/README.md`, and `docs/plan.md`.

## Summary of Findings

1. **Crystalis needs no game-specific work to run.** Mapper 4 (MMC3) with 256 KB
   PRG is the engine's most-exercised non-NROM board, and the stock ROM boots,
   runs its intro, and reaches the title screen and its menu (§1, §2).
2. **Native coverage is 100%, up from 5.9%** (§3). **10,307** seed roots across
   **21** banks, and the build is byte-identical to the unseeded one — which
   matters because a hook site only exists in recompiled code (§3.1). It bought
   hookability, not speed: the LLE PPU is the bottleneck, not the interpreter.
   **Seeding from a boot is not seeding the ROM** — boot-only roots and the
   playthrough's roots overlapped by exactly one address.
3. **The cartridge cannot address a second horizontal page, and that is not the
   same thing as having no off-screen world** (§4). `$2000` and `$2400` are the
   same page, the PPU always generates exactly 256×240, `ciram_index()` drops the
   horizontal page bit on reads *and* writes, and the game's own screen builder has a
   **hard-coded destination stride of 32**. **All of that is about the
   NAMETABLE (a 32-column window), and none of it is about the map.**
   The rule that catches the wrong answers: **a camera or scroll range is a
   statement about the window, never about the map** (§4.8) — a camera
   *clamp* read from the game's code is the one exception, because it is an
   inequality the game authored. The overscan **crop** ships:
   `crystalis.overscan-crop` presents the game's own 248×222 rectangle,
   derived from the box the game draws inside (§4.4).
4. **A wide canvas IS possible, and the shipped feature decodes the location
   from ROM** (§19; mechanism in `widescreen.md` §23). A location is a grid
   of 256×240 screens; the camera is absolute (`$3C–$3F`, clamped to the
   location rectangle) and the host renders the margins from the decoded
   location at that position, **ahead of the camera included**, clipped to
   `[0, W*256) × [0, H*240)` — solid black outside, never padding art. The
   centre stays the machine's own picture; the frame log is byte-identical
   with the feature on or off. Ships as `crystalis.widescreen`, **off by
   default**. (§§20–22 in `widescreen.md` are the superseded strip/count
   model, the first design, and the RCRness model — kept as the record of
   how the question was settled, not as current design.)
5. **Co-simulation against MesenCE works, and passes.** Over a 60-frame boot,
   CIRAM and OAM are byte-exact and all of 2 KB of RAM agrees except one fast
   counter (§5). The two harnesses label frames one apart, which is now measured
   and re-measured every run (§5.1).
6. **A full played session co-simulates end to end** (§6). 2,895 frames through
   a dungeon to the town: CIRAM within 16 bytes on 97.7% of frames, and the two
   sides look identical frame for frame. The documented RNG risk did not
   materialise. The byte state is not byte-exact: it starts diverging at frame
   **215**, not 1980 as first written, and amplifies at 1980 (§6.1a). Every
   class is a counter read one instant apart — the `$06FF` `F0`/`00` pair is
   literally the two sides on opposite sides of a wrap — and none of it is
   visible.
7. **Timing is right.** ~29780 cycles/frame against an NTSC model value of
   29780.5 (§2).
8. **Horizontal mirroring, not vertical** — confirmed in the ROM's own single
   `STA $A000`, the header bit, and the engine's mirroring-aware nametable
   accessor all agreeing (§1, §4.6). It is also why the game pans the camera
   across one nametable rather than scrolling into a second page: with `$2400`
   aliasing `$2000`, a second page would show the same bytes, so the PPU's
   coarse X simply wraps inside the one it has (§4.7).
9. **Input has to be played, not scheduled.** The title screen's attract timer
   swallows anything pressed outside a ~250-frame window (§4). Measured route in
   §6: `START` at frame 2400 leaves the title, `START` skips the naming screen.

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
exactly one `STA $A000` in the whole program, at **`$F2D3`** (fixed bank), immediately after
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

### Measuring it

```bash
# 1. an idle boot -- the attract loop and the menus
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 5000 --ram-init zeros --miss-log tmp/seeds/boot.txt

# 2. a recorded playthrough -- title, dungeon, overworld, town (§6)
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 2895 --input tmp/playthrough/repro.input \
  --ram-init zeros --miss-log tmp/seeds/play.txt
```

`--miss-log` writes `4k:<4K-bank>:<addr> <count>` lines, mergeable across runs.
They drop straight into `src/cycle_seeds.txt` (`[game] cycle_seed_file`), one per
line, with the count informational. Seeding an address that never executes is
harmless — the recompiler decodes the same constant ROM bytes the interpreter
would — so seeds do not need to be *proven* entry points, only plausible ones.

### The result, and the part that was measured the wrong way first

| | unseeded | boot seeds | **boot + playthrough** |
|---|---|---|---|
| Roots | — | 1,811 | **7,642** (18 banks) | **10,307** (21 banks) |
| Native cycles, 5000-frame boot | 8,855,595 (**5.9%**) | 148,885,777 (100%) | 100% |
| Interpreted ROM cycles, boot | 140,030,191 | 9 | **0** |
| **Native cycles, 2895-frame playthrough** | — | **49.4%** | **100%** |
| Interpreted ROM cycles, playthrough | — | ~43.6M (50.5%) | **3** |
| Generated C | 252 KB (2 files) | 1.6 MB (8 files) | **4.3 MB (19 files)** | **5.7 MB (22 files)** |
| `nes_game` | 4.10 MB | 5.36 MB | **6.78 MB** | **7.44 MB** |
| **10000-frame boot** (3 each, median) | 86.2 s | 82.0 s | **82.2 s** | — |
| **2895-frame playthrough** | — | 24.1 s | **23.6 s** | — |
| **14434-frame second route** | — | 49.4% native | **100%** | **100%** |

**The single most useful number in that table is the one the first attempt did not
have.** Boot-only seeds covered 1,811 addresses across 8 banks. The playthrough's
miss log contained 5,832 addresses, of which **exactly one** was already in the
file. An idle boot exercises the attract loop and essentially none of the game.

So the first version of this file made Crystalis hookable on its title screen and
**not in a dungeon** — which is the only place an interesting mod would live.
Seeding from a boot is not "seeding the ROM"; it is seeding the part of the ROM
you happened to watch.

The three remaining interpreted ROM cycles are **one address, `4k:25:9FFF`, hit
once in 2,895 frames** — the last byte of a 4 KB page, reached by falling through
rather than by a call. Seeding it would buy nothing.

**Build cost is not the problem.** All 19 generated files recompile in **0.64 s**
wall. The ~35-minute first build in this project is almost entirely `recomp-ui`;
the cycle codegen is seconds.

### What it bought, and what it did not

**Bought: hookability.** Every seeded address is now recompiled code, which is
where a `[[mod_function_hook]]` site can exist at all (§3.1). **That is the
reason for doing this**, and it is why the file was added only after the oracle
comparison existed.

**Bought, barely: speed.** 86.2 s → 82.0 s over 10,000 frames — **4.9%**, and
reproducible (three runs each side, spread under 0.3 s). Extending to gameplay
added a further 2.1% there (24.1 s → 23.6 s over the playthrough). Real, and far
too small to be the point: the interpreter was never the bottleneck, the LLE PPU
is. Anyone reaching for `cycle_seeds.txt` as a performance fix should know ~5% is
the ceiling it buys on this cart.

Both builds were made from the same tree with only `cycle_seed_file` present or
absent, in the same build directory, so recomp-ui stayed cached and the
comparison is like-for-like.

**Proved it changed nothing else, twice.** The decisive check, and the reason
item 1 was sequenced after item 0: the same ROM and the same input on the 5.9%
build and the 100% native build produce **byte-identical frame logs** — all
8,129,532 bytes of per-frame CPU RAM, CIRAM, palette, OAM and picture across 60
frames.

```
cmp tas/runs/boot60s/cyc/frames.bin tas/runs/seeded60/cyc/frames.bin
  >>> FRAME LOGS BYTE-IDENTICAL
```

**Then again at 4× the scale and 48× the size**, which is the check that matters
because gameplay reaches far more code:

```
cmp <1811-seed playthrough log> <7642-seed playthrough log>
  >>> PLAYTHROUGH FRAME LOG BYTE-IDENTICAL (392 MB)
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

**Satisfied at boot**: `src/cycle_seeds.txt` carries 1,811 roots and
`[game] cycle_seed_file` is wired, so native coverage is 100% over a 5,000-frame
boot (§3).

**Now satisfied on every recorded route.** Boot-only seeds left the playthrough
at **49.4%**; merging the miss logs of two recorded playthroughs took both to
**100%** — 3 interpreted ROM cycles on the first route, 6 on the second.
**10,307 roots across 21 banks.**

The finding worth keeping is *how little any two runs overlapped*:

| | roots it contributed | already in the file |
|---|---|---|
| idle boot | 1,811 | — |
| playthrough 1 (2,895 frames) | 5,831 new | **1** |
| playthrough 2 (14,434 frames: shop, equipment, save, death, reload) | 2,665 new | **1** |

**Seed from the deepest route available, not from a boot — and not from a single
playthrough.** The second session opened three banks (`$1F`, `$20`, `$21`) that
nothing before it had touched, which is where the shop, equipment and save code
lives. No two runs of this game overlap, because a route covers code the others
do not.

Still open, because `--miss-log` merges and never subtracts: the shops, a second
dungeon, save/reload and the ending are not covered by any recorded route yet, so
this file will grow again. Nothing measured so far says that is expensive — the
whole generated tree recompiles in under a second.

---

## 4. Display Mods

> **A paragraph this section used to open with is retracted, and it is worth
> seeing why.** It read: *"The other two directions are not settled by one
> measurement… 'Widescreen' was declared dead on the same page, and that was
> wrong — a wide canvas can show more of this game than the machine's 256 columns
> do, because the game's own map is wider than the window it scrolls (§4.7)."*
> That was the **third** claim in this repository to say a wide canvas is possible
> here, each for a different reason, and §18 measured the map instead of inferring
> it and closed the question the other way. A wide canvas **is** possible; what it
> can contain is **backdrop**. §4.1 below already contradicted it, §4.9 closes it,
> and §18 is the measurement.

**Two ship: an overscan crop (§4.4) and widescreen (§23).** The overscan work
is the longest section here because the first answer was wrong in a
specific, correctable way, and the measurement that corrects it also decides
the feature's whole design.

"Reveal" is dead and needs no gameplay measurement: the PPU generates exactly
256×240, so there is nothing hidden (§4.1). "Widen" took three passes and a played
walk through the whole town to settle, and the answer is that this cartridge has no
off-screen world — §4.7, §4.9, §18.

### 4.1 Nothing can show this game MORE

The NES PPU *always* generates exactly 256×240. Nothing is hidden by the console,
and what sits either side of a scanline is blanking padding in the **backdrop
colour**, not game content — so anything drawn out there is fabricated. (NESdev
wiki, Overscan: *"The NES PPU always generates a 256x240 pixel picture"*; *"The
PPU puts signal in 256 of these and a border at the left and right sides. The
color of this border is the same as the backdrop color."*) The mod built on that
premise widened the canvas to (256+2n)×(240+2n) and reconstructed the ring from
the nametable: plausible on the title screen, entirely made up.

**This is a fact about revealing, not about cropping.** Those are opposite
operations, and reading the first as settling the second is the error §4.2
corrects. An emulator's "overscan removal" is a **crop** — the border comes off
and the picture zooms in — which is what a video of this game in an emulator
shows, and it fabricates nothing.

**Nor is it a fact about showing more of the *game*.** "The PPU generates 256×240"
bounds what a *given scanline* can carry, not how much of the world the game has.
On this cart the two came out the same, but only because the world **is** 256
columns wide (§4.7) — measured on the panning town, not assumed from the nametable.
The questions have been confused here three times: once to kill the mod on a boot,
once to justify a margin that tiled the visible edge three times (§4.5), and once
to bring it back on a camera range that meant nothing. Reveal, crop and widen are
three operations; only the first is
impossible here.

### 4.2 MesenCE's overscan, measured against the oracle

**It is turn-on-able, and the Lua API will not show it.** The setting is
`Nes.NtscOverscan.{Left,Right,Top,Bottom}` in `settings.json`, and it reaches the
presented picture — but `LuaApi::GetRenderedFrame` calls
`SendFrame(..., enableOverscan=false)` while `VideoDecoder::DecodeFrame` passes
`true`. So `getScreenBuffer()` and `getScreenSize()` stay 256×240 at every
setting; `emu.takeScreenshot()` returns a PNG built from the *live* decoder's
buffer and does show it. `getDrawSurfaceSize()` reports the geometry directly.

```
Nes.NtscOverscan 0/0/0/0   takeScreenshot -> 256x240   getScreenSize 256x240
Nes.NtscOverscan 8/8/8/8   takeScreenshot -> 240x224   getScreenSize 256x240
                          getDrawSurfaceSize visibleWidth=240 visibleHeight=224
                          overscan{t=8,b=8,l=8,r=8}
```

**The crop is a pure pixel subset.** `Core/NES/NesDefaultVideoFilter.cpp` writes
`output(x,y) = input(x + overscan.Left, y + overscan.Top)` at a size of
`(256-Left-Right) × (240-Top-Bottom)`. Measured, not read off the source alone:
the 8/8/8/8 crop of a frame equals the sub-rectangle `[8:232, 8:248]` of the
uncropped frame of the same run in **0 of 53,760 differing pixels**. No
filtering, no resampling.

**This project's picture agrees with Mesen's frame-for-frame**, so an identical
crop is directly comparable. Frame 600 of a `--ram-init zeros` run, best
alignment cycle N vs mesen N (k+0), mean per-channel delta **0.151/255**.

### 4.3 A fixed crop is wrong for this cartridge — and "is this edge blank?" is the wrong question

MesenCE's own 8/8/8/8 removes real game art here: on frame 2016 the band it
removes is **57.4% drawn picture** — cave wall, status panel, playfield. But the
reason a symmetric rectangle is wrong is not that the margins are small. It is
that **the right margin does not exist**: the game's box closes on x=255.

**The first attempt measured the wrong thing.** It asked how far in each edge
stayed *flat*, over 242 frames of the recorded playthrough, and got a largest
lossless crop of **0** — then concluded Crystalis was full-bleed and drew a crop
that did nothing. Flatness is the wrong question on this cartridge, twice over:

- **The leftover bands are tiled ART, not blank.** Above the box there is cave
  wall; below it, flat backdrop and then leftover tiling. Neither is flat, so no
  flatness test finds them.
- **The left band is not blank either, only not the same colour every time.** It
  is a solid cream bar on a town screen and flat backdrop on a dungeon screen, so
  a flatness test reports a *different* margin per screen, and taking the minimum
  over all of them yields zero.

The question that works is **"where does the game draw?"**, and the game answers
it itself.

### 4.4 What ships: `crystalis.overscan-crop`, and the rectangle is 248×222

Feature `crop-overscan`, `default_enabled = false`, no options — the rectangle is
a measured property of the cartridge, not a player preference.

**The status bar is the anchor.** It is the same bordered box on every screen
that has one, and its blue field is `x=12..251` inside a 4 px border, so the
box's **outer edge is x=8..255** and its **bottom border ends at y=225**. That
fixes three sides at once:

| side | crop | what is there |
|---|---|---|
| left | **8** | x=0..7, outside the box, and the PPU's left-column fill — the background pipeline cannot output a pixel for the first 8 columns of any scanline, so nothing can ever be drawn there |
| right | **0** | the box's border ends at x=255, the last column; the cave wall runs to the edge and the box closes on it |
| bottom | **14** | y=226..239, outside the box: flat backdrop, then leftover tiling |
| top | **4** | rows 0..3 are a repeating leftover band — a white stripe with small blue and black notches on a dungeon screen, flat backdrop on a town screen, identical from screen to screen — and row 4 is where the game's cave art starts |

**248×222, asymmetric on purpose.** MesenCE's setting takes the same amount off
every side because it has to work for every cartridge; this rectangle is this
cartridge's, and taking 8 off the right as well would cut the cave wall for
nothing.

`venv/bin/python3 tools/overscan_crop.py margin "tmp/ui/f_*.png" --top 4`
re-derives left, right and bottom from the frames; the top is passed in because
it is a judgement about a 4-row band rather than a box edge:

```
62 non-fade frames, 2 with a status bar (of 74 sampled)
  status bar blue field: x 12..251  y 157..221
  => box outer edge: x 8..255, bottom y=225
  => crop  left=8 right=0 bottom=14 top=4
  => 248x222  (89.6% of the pixels kept)
```

- **Lossless, and checked.** The presented picture is the *exact* sub-rectangle
  of the un-cropped one: `248x222 == raw[4:226, 8:256]`, exact, on every frame
  checked.
- **Matches the oracle.** Our crop and MesenCE's crop with the identical
  `8:4:0:14` on the same frame: **0 of 55,056 differing pixels** at tolerance
  4, max per-channel difference **1/255** — the palette-emulation difference
  every cross-renderer comparison here carries.
- **Presentation only, and proved.** `--frame-log` with the crop on and off is
  **byte-identical, 81,295,212 bytes over 600 frames**. `--screenshot` stays
  256×240 with the crop on, which is correct: it is the co-simulation
  measurement path and has to stay comparable to MesenCE's frame diff.

**No engine patch, no `game.toml` key, no cycle seed.** `cyc_host_extras.h`'s
`present` callback returns the game's own ARGB buffer with its own width and
height, and `--present-out` writes it. The crop is that hook and nothing else.

### 4.5 Widescreen — the reconstruction worked, the premise did not

The compositor resolved canvas pixels from the frame's own state — line scroll →
nametable tile → attribute → palette → pattern bytes, through `cyc_render_*` —
and **agreed with the machine's background capture on 396 of 400 frames**, so the
background reconstruction is correct for this ROM and the seam gate works.

The output was still wrong: it **tiled the title logo three times**. The margins
computed their nametable page as `(world_column >> 8) & 1`, and on this cartridge
**`$2400` is an alias of `$2000`**, so each margin was handed a copy of the
visible edge.

The tiling is a real defect and its *reason* is right: a margin that reads page
`(wx >> 8) & 1` is reading a page that does not exist twice on this board. But the
premise underneath it — that there is no world past column 255 to read — **is also
wrong**, and it took §4.7 and then §18 to establish that, three passes and a played
walk later. **The compositor was reading the right thing from the wrong source:**
the nametable holds a 256-column *window* onto the map, not the map.

### 4.6 The first measurement: right about the mirroring, wrong about the world

Run with `CRYS_TRACE=1`, sampling **every frame** (not just presented ones, which
is how a first attempt read `x 0..0` and got the wrong answer):

```
crys: 2500 frames, scroll x 0..496  y 0..479
      6 frames scrolled past column 255, first at frame 2468
crys: horizontal nametable pages $2000 vs $2400 differ in 0 of 1024 bytes   <- ALIASED
```

- **`y 0..479`** — two nametables stacked vertically. That is what horizontal
  mirroring looks like, and it agrees with the ROM's own single `STA $A000`
  (bit 0 set) at `$F2D3` (§1, and re-verified in §9.5). **Still true.**
- **`$2000` and `$2400` differ in 0 of 1024 bytes** — read through the engine's
  *mirroring-aware* accessors, not from CIRAM offsets. They are the same page.
  **Still true**, and it needs no gameplay measurement at all: it follows from the
  mirroring bit.
- The 6 frames past column 255 are scene-transition wipes.

**What this did not establish: that the horizontal world is 256 columns.** What it
establishes is that the **nametable** is 256 columns wide. Those are different
questions, and the first implies the second only if the map's width is the
nametable's width — a property of the game's map, not of the board. Nothing in a
2,500-frame boot can answer it, because **a boot never reaches a map that pans**:
2,487 of the recorded playthrough's 2,895 frames have no horizontal scroll at all,
and the town is the exception.

### 4.7 The map that pans: the town, measured

The town after the cave pans. Measured by replaying the recorded route and then
holding one direction, so the game does the walking and nothing is hand-timed:

```bash
# tas/vectors/crys_town_right.input = crys_playthrough.input + "2750 RIGHT"
CRYS_TRACE=2 CRYS_TRACE_CSV=tmp/x/scroll_town_right.csv \
  ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 6000 --input tas/vectors/crys_town_right.input --ram-init zeros
```

| | |
|---|---|
| camera while walking | tracks the player, **2 px/frame** (37 frames of +2, 17 of +1 on the last steps) |
| camera, held RIGHT | **145 → 236** between frames 2750 and 2822, then **holds 236** for the remaining 3,178 |
| camera, held LEFT | 145 → 0 by frame 2835, wraps to 510 and settles at **505**, and holds — world x **-7** |

**That range is the camera wrapping, not a 499-column world. This section's first
draft said otherwise and was wrong.** `[-7, 492)` was read off the camera's minimum
and maximum, and the number it produced — 499 columns, "about twice the nametable",
"the game streams columns into the window" — was a fact about the *camera*, not
about the map. Three measurements kill it, and any one of them would have done:

```bash
# 1. is the nametable's content moving as the camera does?
venv/bin/python3 tools/tas/../world_extent.py <a.png> <b.png>   # see below
```

| | measurement | reading |
|---|---|---|
| **does the nametable slide?** | camera 220 → 180 is 5 tiles of pan; **913 of 1024** nametable tiles byte-identical, and the columns that changed (6, 14, 22–27, 30) are scattered, not shifted | a window that slides rewrites whole columns. This one does not move. |
| **is the picture a shifted copy of itself?** | the machine's own frames at those two cameras align at **exactly +40 px** — the camera delta — at **5.95%**, against **27%** at ±1 | the picture *is* the nametable, shifted. The map is whatever the nametable holds, and the camera is panning across it. |
| **can the cartridge address a second page at all?** | `ciram_index()` (`hw_ppu.c:97-101`) builds the CIRAM address from `v` bits 0–9 plus `hw_cart_ciram_a10()`, and `HW_MIRROR_HORIZONTAL` takes A10 from **bit 11** — so **bit 10, the horizontal page bit, is dropped on reads and on writes** | the PPU's 6-bit coarse X wraps inside 32 columns and the game cannot write a second horizontal page even if it tried. **256 columns is a hard ceiling on every screen**, independent of any measurement. |

`tools/world_extent.py` is the second row, made runnable:

```bash
venv/bin/python3 tools/world_extent.py \
  tmp/namet/shots/s%05d_02700.png tmp/namet/shots/s%05d_02720.png
#   best shift +40 px: 5.95% of 44400 px differ
#   PEAKED. The picture is the nametable shifted, so the map is whatever the
#   nametable holds and the camera is panning across it. A camera range wider
#   than that map is the camera wrapping, not world.
```

It searches **signed** shifts, and that is load-bearing. The one-sided version of
this search reads as "no peak, so the world is wider", which is how the first
retraction got made: the peak is at **+40** and the camera moved **−40**, so a
search over positive shifts only misses it. The tool proves the effect in both
argument orders — swapped, the peak moves to −40.

**Why the camera range is 243 px at all.** The coarse X is 6 bits and only 5 of
them index a column; the 6th is the page bit, which this board drops (§4.9). So
the camera runs 0–511 over a 256-column map and wraps. Held RIGHT it stops at 236,
held LEFT at world x −7 (≡ 505 mod 512). **The clamp is a property of the camera,
and it states nothing at all about the map.**

**`CRYS_TRACE=2` is what makes this answerable**, because level 1 cannot: over the
recorded playthrough the camera sits at world x **273** for 140 consecutive frames
and then walks down, so a min/max and a "first frame past 255" line both read as
one steady value and say nothing about the range. Level 2 writes
`frame,sx_lo,sx_hi,sy_lo,sy_hi` per frame over **all 240 scanlines** — the game
splits the scroll mid-frame, so two scanlines are two of several bands, and the
question is what the machine can *display*.

**Three bands on a frame, and which one is the camera matters.** `CRYS_TRACE=3`
at frame 2600:

```
y   0..47   sx=257 (world x 273)  sy=192..239  mask=$18   bgpat=$0
y  48..191  sx=1                 sy=0..143     mask=$18   bgpat=$0
y 192..239  sx=0                 sy=435..479   mask=$08   bgpat=$0
```

Rows 192–239 are the status bar, pinned at world x 0 by the MMC3 IRQ handler's
mid-frame `$2006`/`$2005` rewrite (§9.2) — its scroll is whatever that handler
leaves in the address latch, **not a camera**, and a margin that took one scroll
per frame would smear the town's left edge sideways along the HUD. Rows 0–47
carrying world x 273 while rows 48–191 carry world x 1 is a transition artifact:
the town's top band is a repeating fill and the seam at row 48 is invisible in
the picture (checked by zooming the band).

**The bound is the camera's range, and it is not the map's width.** `[-7, 492)` is
the union of what the game's camera clamp permits over a map the picture shows to
be one nametable wide. Past it there is nothing to draw, because there is nothing
past it.

### 4.8 The mistakes worth remembering

There were three, and the third is the expensive one.

**1. Never infer a world extent from which nametable pages differ.** The first
attempt concluded "512-pixel-wide world" by comparing two nametable pages in CIRAM
and finding 432 of 960 tile bytes different. **That measured the wrong pair.** With
horizontal mirroring the two *physical* pages are `$2000` and `$2800` — the pair of
**vertical** nametables. Whether they differ says nothing about horizontal extent,
and building on it produced the tiling above. Read the mirroring-aware accessor,
or read the game's scroll.

**2. Never read the nametable's capacity as the world's width.** The second attempt
did everything right — sampled every frame, used the mirroring-aware accessors,
checked the game's own scroll — and still concluded "the horizontal world is 256
columns", because it measured **a 2,500-frame boot**, and a boot does not pan. The
nametable is 256 columns wide *by construction*; the map is whatever the game
chooses to put through it. The two are equal only when the game never moves the
window, and the one panning map this playthrough reaches is nearly twice as wide as
the window.

**3. Never read the camera's range as the world's width — the converse of mistake 2,
and it is the one that cost a feature.** §4.7 spent a session measuring a camera
range of `[-7, 492)` and called it a 499-column world, then wrote that into three
files. Mistake 2 warned against reading the *nametable's capacity* as the world;
this one read the *camera's travel* as the world, which is wrong in the other
direction and just as confident. Both errors are the same error: a number the
game hands you, promoted to a statement about the map.

**The rule that catches both: a scroll or camera range is a statement about the
window, never about the map.** To say anything about the map's width you have to
look at the map — the picture, or the data the game expands it from. And the test
that settles it is not a range at all:

> **Does the picture shift when the camera moves?** If the machine's own frame is a
> clean shifted copy of itself, the map is whatever the nametable holds and the
> camera is panning across it. If it is not, something is being rewritten and the
> nametable is a window into something wider.

This is one build and two screenshots. It was available the whole time.

```c
/* Is this world column one the game can ever display? */
static int sdb_ws_in_bounds(int wx) { return wx >= SDB_WS_LO && wx < SDB_WS_HI; }
```

*the world's bounds are **the game's**, and anything outside them is backdrop.*
Without that a widescreen feature is either a mirror — here, the tiling of §4.5 —
or a guess. **And "the game's" has to be measured on a map that pans:** the clamp
is the only place the game states the limit, and a screen that never scrolls
states nothing.

**But the clamp is not the map.** This guard is necessary and not sufficient. The
sibling's `SDB_WS_LO`/`HI` come from a **camera clamp read out of the game's own
code** — `$E6AF` / `$E6B9` in Super Dodge Ball, verified byte-exact — and *not*
from its map data, which is what this paragraph used to say. **The distinction is
the whole lesson and it is worth stating plainly: the right answer came from the
camera, and the right answer is a clamp.** A clamp is an inequality the game
authored, so it states a limit the level designer chose. The min and max of a walk
are only where the player happened to stop, which is mistake 3 — the mistake that
cost a feature here, and the one that a reader is most likely to repeat.

### 4.9 Widescreen on this cartridge: the nametable is 32 columns wide, and that is not the map's width

> **THIS SECTION'S VERDICT WAS WRONG, AND §19 UNDOES IT.** Everything below is
> about the **NAMETABLE**, and it was read as being about the **map**. §19
> measured the map instead, from the game's own writes, and found it **wider**
> than the screen. The three measurements below are still true — they are the
> hardware's and the builder's shape — and they are the reason the map has to be
> *streamed* through a 32-column window, not the reason it is 32 columns wide.
> **The rule: a number the game hands you about its window is not a statement
> about its map.**

**The cartridge cannot address a second horizontal page.** §4.7 measures it two
ways from the picture and once from the hardware, and all three agree:

1. **The map is one nametable wide.** The town's frame is a pure +40 px shift of
   itself when the camera moves 40 px (5.95% against 27% at ±1).
2. **The nametable does not slide.** 913 of 1024 tiles byte-identical across 5
   tiles of camera travel.
3. **The cartridge cannot address a second horizontal page.** `ciram_index()` drops
   v bit 10 on reads *and* writes, and `HW_MIRROR_HORIZONTAL` takes CIRAM A10 from
   bit 11. 256 columns is a hardware ceiling, on every screen, not a property of
   the town.

So the composite renderer's two documented routes both terminate here. The engine's
own `docs/CUSTOM_RENDERER.md` §4 draws exactly this line:

> **Classic re-expand widescreen** … Use it when *the game's own nametables already
> contain more world than the 256-px viewport* … use `ppu_renderer_set_custom_render()`
> when *the game does not have the off-screen content in the nametables*

**What this ruled out is the re-expansion route**: the nametable does not carry
more world than the viewport, so it cannot be re-expanded into a wider one. **It
did not rule out the map.** §19 found the wider world anyway, in the game's own
writes, and the feature that ships reads it from there.

> **This paragraph named the wrong routine. Read §18.2 before using it.**
> It called `$C67D` "the game's own screen builder" and read its structure as proof
> that the nametable is a screen rather than a window. **It has 8 descriptors, not
> 32, and it never draws the map** — over a 14,434-frame playthrough it fired only
> for the water and torch animation. The real builder is the **rectangle drawer at
> `$81F0`**, whose destination stride is hard-coded to 32 and whose source is a
> self-describing `[ptr, W, H]` ROM block. The stride below is still what makes
> the nametable a 32-column window; §18.2 has the routine.

**And the game's own screen builder confirms the window's shape** — the rectangle
drawer at `$81F0`, not `$C67D`. It walks a self-describing ROM block of
`[pointer, W, H]` and copies `W×H` tile bytes straight into the nametable with a
`STA $2007`, each `+$06FE`, **advancing the destination by a hard-coded `$20` = 32
per row**. There is no map decoder and no per-frame map expansion, so the
nametable is a 32-column window — and §19.2 shows the game **streaming the map's
columns through it** as the camera walks (research §18.2, §18.3, §19.2).

**What this costs and what it leaves.** The compositor, the world cache, the seam
gate and the overscan crop geometry were all sound and are worth keeping as
scaffolding and as a worked example of the failure. The crop ships and is
independent. `docs/plan.md` item 6 carries the engine question that would have to
be answered *first* if a future cart did have off-screen world — see §4.11.

**The crop is the base rectangle, not a sibling feature.** Had a wide canvas been
possible it would have to be built on the measured **248×222** (§4.4), because
those 8/4/0/14 pixels are leftover tiling and the PPU's left-column fill and would
otherwise sit at the outer edge of the wide frame — the artefact the crop exists to
remove. Two consequences: the aspect widths have to be recomputed from **222 rows**
rather than 240, and the crop must be the wide feature's *default* state rather than
an independent toggle, so "wide, junk edges" is not a reachable combination.

The widths, by the engine's own rounding — `2*floor(rows*aspect/2 + 0.5)`, then
forced even so the stock 256 stay centred:

| | 240 rows (stock picture) | **222 rows (the crop)** |
|---|---|---|
| 16:9 | 426 | **394** |
| 21:9 | 560 | **518** |
| 32:9 | 854 | **790** |

Using the stock widths against a cropped height silently ships 34:9.

### 4.10 How the game builds a screen: the descriptor blitter at `$C67D`

> **SUPERSEDED IN PART — see §18.2.** Two corrections, both measured:
> `$C67D` has **8** descriptors, not 32, and it is **not the screen builder** —
> it is an 8-entry VRAM blitter over a 256-byte HUD tile window that fires only
> for the water/torch animation and never draws the map. The real builder is the
> rectangle drawer at `$81F0`, whose destination stride is hard-coded to 32 and
> whose source is a self-describing `[ptr, W, H]` ROM block. Everything below
> about `$6200` is still true; everything implied about the *map* is not.

Read once, and it answers three questions nothing else in this repo had answered.
Disassemble with `venv/bin/python3 tools/dis65.py` — **see the trap in §4.12 first,
a wrong bank offset still produces plausible-looking vectors.**

The blitter at `$C67D` (listing omitted per the house rule against multi-line disassembly excerpts) walks the 8-entry descriptor list at `$6200` — four bytes per entry: nametable address high/low, length, source index — sets `$2006` from the descriptor, and copies tile bytes from `$6000+Y` and attributes from `$6100+Y` into `$2007`.

| | |
|---|---|
| what it is | a **descriptor-driven VRAM blitter**. **8** four-byte entries at `$6200`, each `(nametable address, length, source)`, consumed until entry byte 0's bit 7 clears — **not the 32 this table used to say**; §18.2 established the count and the 32-entry figure below is the retraction |
| where the data comes from | **`$6000+Y`** for tiles and **`$6100+Y`** for attributes — both inside the cart's **8 KB battery RAM** (`$6000`–`$7FFF`, §ROM specs) |
| who calls it | the NMI at `$F3B6`, at `$F417` (`JSR $C67D`), after OAM DMA and after stashing `$02`–`$05` into `$07D8`–`$07DB` |
| what it means | **it is not the screen builder, and it never draws the map.** Over a 14,434-frame playthrough it fired on six frames' worth of 24–48 bytes: the water and torch animation. The screen builder is the rectangle drawer at `$81F0` (§18.2) |

**Three consequences, all measured or read rather than assumed:**

- **The nametable is a screen, not a window.** It is drawn once per screen change
  and left. That is why four things sit in it at once on a town frame (§4.5) and why
  it does not move when the camera does (§4.7).
- **The "raw values that turn into graphics" are not the game's doing.** There is no
  decode step to find. What produces that effect is the widescreen cache
  re-anchoring each world column from `cam>>3` every frame, so a column learned on
  one screen is *re-assigned* as the camera walks and the margin visibly resolves.
- **`$6200` is a readable statement of what the game intends to draw.** It is a
  better diagnostic than anything scroll history can give: it names the address and
  the length before the blit lands. Worth having for any future question about a
  screen's layout.

Also worth recording from the same pass: `$F8D0` is a **palette blitter**, writing
32 bytes from `$6140,X` to `$3F00` with `PPUMASK=0` — battery RAM again, so those
are saved per-slot palettes, not a fixed table.

### 4.11 The engine question a wide canvas would still need answered

Recorded because it is a real capability gap and it is *not* settled. The compositor
could not reproduce the machine's own background on a panning frame:

| | seam diff, 61,440 px |
|---|---|
| boot / title — the game does not split the frame | **382** |
| town, frame 2740, camera 145 — the game splits via the MMC3 IRQ at `$F443` | **30,657** |

Isolated on the town frame, with the probe written **inside** the dump block so the
scroll table and palette RAM come from the same frame as the capture (they move
every frame; a probe from another frame compares two different games and answers
nothing):

- the capture is real — it matches the machine's own screenshot to **335** px, the
  players;
- the palette is right — every background pixel resolves to a palette RAM entry;
- the CHR is right — brute force over all 512 tiles × 8 fine rows × 4 palettes
  reproduces individual runs exactly, and CHR is byte-identical at frame begin and
  at composite;
- **0 of 3,036** non-uniform playfield tile-runs are produced by the cell
  `cyc_render_line_scroll_*` names, and **94%** by *no* cell at any palette. At
  y=200 the accessors name page 0 row 23; all 329 cells that actually produce those
  pixels are on **page 1**.

So the per-line scroll record disagrees with the hardware about which vertical
nametable the line fetched from. `capture_line()` takes `ppu.v` at **dot 1**
(`hw_ppu.c:47-55`, called at 1113), and the tile a line shows was prefetched during
dots 257–320 of the line *before*; where the game's split handler rewrites `$2006`
in that window, the two can differ.

**This is a suspicion, not a finding, and it must not be patched as one.** The dot-1
point may well be correct, a fixed scanline offset was tested and does not exist
(k = −3…+3 all score within 2% of each other), and no failing hypothesis has been
exonerated. The experiment that would settle it is one temporary instrumented
build: record, per line, the address the PPU actually presented at the nametable
fetch commit, and diff it against `cyc_render_line_scroll_*`. Only then is there a
patch to write, and it would go in `patches/` as strictly additive — a new field on
`CycLine` and a new accessor, leaving `cyc_render_line_scroll_*` untouched so every
other recomp is byte-identical.

**It is worth doing anyway, and not for this project.** The sibling project's
resolver reads the same two accessors and reproduces its own background. If these
are unreliable on a frame-splitting game, that is a live question for it too.

### 4.11.1 The isolation: an instrumented build, and one reversal

Two diagnostics went into the PPU and were then reverted — `hw_ppu.c` is back to
pristine and `git -C external/nesrecomp status` is clean.

**1. Does the CHR bank move during the frame?** Eight CHR bytes at a **fixed**
address, `$1000`, read at dot 6 of every visible line. **No.** Lines 0–231 all
return the same bytes, and they are what `cyc_render_chr` returns at composite
time. Lines 232–239 are pre-render/NMI lines where rendering is off, so those reads
are meaningless. **CHR banking is not involved, and there is no per-line MMC3 state
to expose.**

**2. Does `cyc_render_line_scroll_y()` report the row the PPU fetched?** The VRAM
address was recorded at the first nametable fetch of each line (`ppu.vbus` in
`bg_fetch` case 1) and decoded properly:

```
low byte     = octal_latch = v bits 0..7 = coarseX(0..4) | coarseY(0..2) << 5
address 8,9 = v bits 8,9                = coarseY(3..4) << 8
address 11  = v bit 11                  = CIRAM A10 on this board
```

**It does not, and this section got that wrong the first time.** A first pass
decoded coarse Y as `(addr >> 5) & 0x1F`, which mixes coarse X bits 3–4 into the low
bits of coarse Y, and reported "the accessors agree on 195 of 240 lines". Decoded
correctly, on the town frame at camera 145:

| | measurement |
|---|---|
| coarse row, fetched minus accessor | **+3 on 144 of the 192 playfield lines**; −27 on 24; +15 on 18; +14 on 6 |
| vertical nametable page | **disagrees on rows 168–238**, 56 lines |
| horizontal | the fetched coarse X is one tile right of screen column 8, which is the tile the 2-tile prefetch is fetching, not a disagreement |

**+3 coarse rows is 24 world pixels.** It is not a uniform lag and not a fixed scanline
offset — which is why testing the resolver with the scroll read from line `y + k`
(k = −3…+3) found nothing, and why the bug survived every shift scan: **the error
varies by line, so no single offset fits.**

**So the engine is at fault after all, and the earlier "sound on the playfield"
conclusion in this section was wrong.** The mechanism is not established — a tile's
NT fetch on hardware happens a scanline or two before the line it feeds, and this
engine's dot-1 capture plus `increment_y` bookkeeping does not evidently land on the
same row the fetch used. Work out which needs more care in the PPU timing than this
pass should spend without checking in first.

**What this makes the target for a patch**, and it is much narrower than "expose the
fetch address": `capture_line()` (`hw_ppu.c:47-55`, called at dot 1 from line 1113)
must record a `v` from which `cyc_render_line_scroll_y()` returns the row the line
actually fetched, and it does not on a vertically scrolling frame. The patch goes in
`patches/`, strictly additive — leave `cyc_render_line_scroll_*` alone if a new
accessor can carry it, so every other recomp stays byte-identical. **Ask before
touching the submodule, and never commit in it.**

**Worth raising with the sibling, which reads the same two accessors.** If this
displaces the row by 24 pixels on a scrolling frame it would affect their resolver
too, and it has not reproduced for them — so either their game does not scroll
vertically through a fine-Y boundary on those frames, or there is something else.
Worth one question to them.

**One thing the instrumentation caught that was worth catching.** The first CHR
probe recorded each line's *own* first tile and read its variation — 18 distinct
patterns across 240 lines — as a bank switch. It was measuring something other than
what it claimed. Re-run at a fixed address: no bank change at all. **A diagnostic
that varies because it measures the wrong thing looks exactly like a finding**, and
this section now contains that mistake twice — once in the probe and once in the
decode.

**The attribute layout is textbook, and that one is settled.** `tools/attr_layout.py`
scores whole pixels against the machine's own capture over the address and quadrant
space (one byte per 1×1/2×2/4×4/8×8 tiles, quadrant row- or column-major). Run
against the **boot** frame first, where the resolver is known good, it separates the
candidates cleanly:

```
0.00% wrong   one byte per 4x4 tiles, quadrant row-major (textbook)
1.66% wrong   one byte per 4x4 tiles, quadrant column-major
10.76% wrong   one byte per 2x2 tiles, quadrant column-major
16.19% wrong   one byte per tile
```

On the town the same tool gives **45.88%** for textbook and nothing better, and a
pixel-level split says **21,387 of 47,616 playfield pixels are ones no palette can
explain at all** — the ink/no-ink pattern is wrong, which is the +3-row displacement
above showing up as wrong tiles. **The tool finding a clean winner on a known
positive is what makes its negative on the town readable.**


### 4.12 Tooling traps found in this pass

- **The payload is 256 KB PRG *and then* 128 KB CHR — 393,216 bytes of both.** Taking
  `len(rom) − 16` as the PRG size puts every bank offset 128 KB out, and it fails
  *quietly and plausibly*: the `$FFFA`/`$FFFE` vector reads come back as `$070F` and
  `$8040` instead of the real `$F3B6` and `$F443`, and the fixed bank disassembles as
  `FF FF FC E4 88 08 …` — a sweep of filler, which reads as an unmapped region rather
  than as wrong arithmetic. PRG ends at `16 + 0x40000`; CHR follows it and is **tile
  data**, so "the last N bytes of the file" lands in graphics.
  **Worth saying what is *not* a trap:** the fixed slot is the last 8 KB at `$E000`,
  but `16 + (prg − 0x4000) + (addr − 0xC000)` and
  `16 + (prg − 0x2000) + (addr − 0xE000)` agree for every address in `$E000`–`$FFFF`.
  The bank size is not where the 128 KB went — the region boundary is.
- **A linear sweep of the fixed bank finds no nametable writes, and that looks
  conclusive.** All 32 `STA $2007` at `$E000`–`$FFFF` are the palette blitter at
  `$F8D0`. The map writer is in **bank 30**, which MMC3 maps into `$C000`. Scan all
  32 banks by `STA $2007` density before concluding anything.
- **A diagnostic taken at a different frame than its reference compares two
  different games.** The per-line scroll table and the palette RAM both move every
  frame. Write a probe inside the same block that writes the capture.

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

## 6. A Played Session, Co-Simulated End to End

The first accuracy result in this project (§5) stopped at a 60-frame boot. This
is the same gate run over a **complete recorded playthrough** — power-on, title,
character creation, story, a dungeon, the overworld, and the town.

The vector is a real played session, not a schedule: `tools/play_record.sh`,
2,895 frames, 84 input steps, 567 frames with a button held. It is tracked at
**`tas/vectors/crys_playthrough.input`**, because this section is not reproducible
without it — both `tmp/` and `tas/*.tas.json` are gitignored, so a fresh clone
would otherwise have no way to re-run the result every accuracy claim rests on.
It is 117 lines of `<frame> <buttons>` and contains no ROM bytes.

```
title screen      ~2200-2490   cursor on START
story intro       ~3100
naming keyboard   ~5400        START skips it
dungeon           ~1900-2000
overworld         ~2040+
town              ~2850
```

### 6.1 The result

Measured on **every one of the 2,895 frames**, cycle frame N+1 against MesenCE
frame N:

| | |
|---|---|
| **CIRAM byte-exact** (the world's tile layout) | 37.5% of frames |
| **CIRAM within 16 bytes** | **97.7% of frames** |
| CIRAM over 100 bytes off | 0.8% of frames (24 frames) |
| OAM byte-exact | 47.5% of frames |
| CPU RAM byte-exact | 6.6% of frames |

Mean differing bytes per frame, by region:

| region | RAM | OAM | CIRAM |
|---|---|---|---|
| 0–300 | 2.2 | 0.0 | 19.2 |
| 300–600 | 23.0 | 2.6 | 13.9 |
| 600–1200 | 18.5 | 4.5 | 4.1 |
| 1200–1980 | 12.4 | 7.7 | 4.0 |
| **1980–2400** | **152.1** | **128.1** | 7.2 |
| 2400–end | 164.3 | 130.3 | 5.5 |

Two things are true at once and both matter. Through frame ~300 the two sides are
effectively identical. From ~1980 the byte state genuinely diverges by an order
of magnitude and **never recovers**. In between is a band that differs constantly
but never accumulates.

**And yet the game looks the same.** Frames 2100 and 2700, Mesen left and the
cycle backend right, are visually indistinguishable: same player position, same
enemies, same HUD, same town layout. So the divergence from 1980 is real in the
byte state and invisible on screen.

### 6.1a It does not start at 1980 — it starts at 215 and amplifies at 1980

The first cut of this section said the state "diverges permanently from ~frame
1980". That is **where the magnitude jumps, not where it begins**, and the
distinction matters. Taking the first frame at which each divergent address
differs, at every frame:

| address | first differs | cycle | mesen |
|---|---|---|---|
| `$01FA` | 4 | `98` | `9A` |
| `$06FF` | **215** | `F0` | `00` |
| `$014A`-`$014C` (3-byte) | **216** | `00` | `01` |
| `$0245`,`$0247` (OAM shadow) | 430 | sprite data | `00` |
| `$0281` (OAM shadow) | 441 | sprite data | `00` |
| `$0008`, `$07FF` | 1022 | `00` | `FF` |

**Every one of those is a value sitting on opposite sides of a wrap.** `$06FF`
reads `F0` on one side and `00` on the other; `$0008` reads `00` and `FF`. Those
are not two different computations of a counter — they are one counter sampled
just before and just after a 256-rollover. The three-byte group at `$014A` reads
`00` against `01`, an increment seen on one side and not yet on the other.

So the sequence is: **the two harnesses sample at slightly different instants from
frame ~215**, which shows up as a constant ±1 on a handful of counters and stays
at 2–10 bytes per frame for most of the run; then around frame 1980 the game's
**sprite-list bookkeeping** acts on those counters and the divergence becomes
large. The OAM-shadow addresses (`$0245`-`$0281`) are downstream of that, not
independent of it.

### 6.2 Why the byte differences are not what they look like

**This is not alignment jitter.** Choosing the better shift separately for every
frame instead of one global shift changes almost nothing — 187 clean frames vs
188. If a wrong offset were the whole story, per-frame selection would collapse
the diffs. It does not.

Each residual class was identified rather than assumed:

- **Sub-frame sampling phase** — `$01F5` differs on 50% of frames, `$01F8`,
  `$0045`, `$0046`, `$06FF`, `$014E`, `$0220`, `$0628-$062B` on ~30% each. These
  are per-frame counters; each differs on some frames and not others, never
  accumulates, and is the same signature §5 found on the 60-frame boot.
- **`$0008` is a constant +2** on every frame from 1980 (C4/C2, 6D/6B, 42/40,
  83/81). A timer read a hair apart, not a position.
- **OAM is the same sprites in a different slot order.** At frames 2100, 2200 and
  2400 the on-screen sprite set is identical and only the ordering differs —
  Mesen slot 28 holds what the cycle backend had one slot later. This matters
  only for two overlapping sprites of equal priority. Past 2600 the on-screen set
  itself differs, in slots holding sprites outside the visible X range.
- **The palette burst is sampled mid-write.** At frame 1420 the game is rewriting
  its palette and the two sides sit at different points in that burst: `$3F00`
  reads `0x0F` on ours and `0x00` on Mesen. That is exactly the visible
  difference — black backdrop on the right, grey on the left, with every tile in
  the same place.
- **`$3F10/$3F14/$3F18/$3F1C` differ on every frame** — the sprite entry-0 mirror
  documented in §5. The engine keeps them at stale `0x00`; Mesen mirrors `$3F00`
  into them.

### 6.2a The chaos test: this game is frame-timing sensitive

Worth knowing before reading anything into a byte diff. Take MesenCE, run the
same ROM, and delay **every input edge by exactly one frame**:

| frame | pixels differing >64 |
|---|---|
| 200 | 0 |
| 320 | 479 |
| 400 | 1223 |
| **2000** | **16,836 (27% of the screen)** |
| 2600 | 273 |

One frame of input delay produces a **visible** picture difference from frame 320
onward. This game is not forgiving about timing.

That reframes §6.1: the two implementations agreeing on the picture for 2,895
frames means they agree not merely on state but on **which frame every one of 37
input edges lands on** — which is a much stronger claim than it first reads as.
And it means byte-exact state over thousands of frames is not an attainable goal
for *any* two independent implementations; a sub-frame sampling difference is
going to become a state difference, always. The question is only whether it stays
invisible, and here it does.

### 6.3 The RNG risk did not materialise

The standing worry was that Crystalis rolls its dungeons and loot from an RNG in
RAM, so the two sides would diverge the moment a roll was compared. **They did
not.** The session goes through a dungeon, out through the overworld and into the
town, and the picture stays identical throughout. The addresses that diverge from
1980 onward are player and timer state (`$0008`-`$000E`), not an RNG cell.

That is the answer `plan.md` 0 was waiting for, and it is a good one.

### 6.4 Two alignments, not one — a defect this run found in the harness

The **picture** and the **state** snapshot at different points in the frame and
need different shifts. On this run, measured directly:

| | cycle frame N vs mesen frame N | vs N+1 |
|---|---|---|
| picture, frame 2000 | **0 px** | 3 px |
| picture, frame 2700 | **113 px** | 16119 px |
| picture, frame 2800 | **0 px** | 5 px |
| RAM (60-frame boot, §5) | 258 | **14** |

`diff_tas.py` derived its shift from RAM and then reused it for the pictures, so
it compared pictures one frame off. It now detects and prints the picture
alignment separately.

Two more things it was doing wrong, both removed:

- **It mapped both sides to palette indices.** Cross-renderer palette emulation
  differs, so nearest-match assigns different indices to the same colour: it
  reported "0.0% match" on frames that are visibly identical. It now compares
  per-channel RGB with a tolerance of 64/255 — a measured separator, since
  palette noise stays under it and content differences blow past it immediately.
- **It printed that number as if it were a verdict.** It now says plainly that it
  is not a gate, because it is not one. CIRAM is the renderer-independent signal
  and side-by-side PNGs are the confirmation.

### 6.5 What this does not establish

**The byte state is not byte-exact, and §6.1a says that starts earlier than first
claimed.** It begins at frame ~215, stays at 2-10 bytes per frame, and amplifies at
~1980. Every class is identified as a counter or bookkeeping value sampled one
instant apart — the `$06FF` `F0`/`00` and `$0008` `00`/`FF` pairs are literally
the two sides on opposite sides of a wrap. But identified is not correct, and the
sprite-evaluation-order consequence in particular has not been tested against
hardware, only against MesenCE.

**One playthrough is one playthrough.** It covers the cave, the dungeon, the
overworld and the town. It does not cover the shops, the second dungeon, a boss, or
saving and reloading.

**The picture comparison is not a gate.** Cross-renderer RGB cannot be one. The
claims here rest on CIRAM byte-comparison and on looking at both sides, not on a
pixel metric.

---

## 7. Battery Saves: the Emulator Was Fine, and the Game Erases Part of Its Own Save

Reported as "saving doesn't work: CONTINUE skips the menus and drops me into the
first cave". Three wrong conclusions were reached here first. All of them are
recorded, because each is a trap worth keeping.

### 7.1 What is actually happening

**The emulator loads the save, and the game accepts most of it.**

Booting with the game's own save file and diffing the file afterwards, per region:

| save region | after a cold boot |
|---|---|
| `$7100-$73FF` block 0 live | **untouched** |
| `$7400-$76FF` block 0 shadow | **untouched** |
| `$7700-$79FF` block 1 live | **untouched** |
| `$7A00-$7CFF` block 1 shadow | **untouched** |
| `$6D00-$6FFF` block 2 live | **rewritten**, 46/768 bytes |
| `$7D00-$7FFF` block 2 shadow | **rewritten**, 46/768 bytes |

So two of the game's three save blocks survive a cold boot byte-for-byte. The
save **is** read.

**Block 2 is erased by the game itself, unconditionally, every cold boot.** The
reset path calls `$F1CD`, which tests nothing:

The reset path at `$F1CD` (listing omitted) zeroes `$700E/$700F`, copies `$6F` into `$7005`, sets `$17` and calls `$C427`, then jumps straight into the block-2 writer at `$F219`.

and `$F219` writes a ROM template (`PRG $02FE00`, which itself ends in `'AMI'`)
into `$6D00`/`$7D00` and zeros into `$6E00`/`$6F00`/`$7E00`/`$7F00`.

**That is the game's own design, and it happens identically on real hardware.**
It is not something an emulator can or should "fix".

### 7.2 The save format, which is not text

The acceptance test at `$F0A4` is a redundancy check plus a 3-byte signature —
there is no text parse anywhere:

> for each block, the 768 bytes of the **live** copy must equal the 768 bytes of
> its **shadow** copy, **and** bytes `+$FD,$FE,$FF` of the live first page must be
> `41 4D 49` (`'A','M','I'`).

| block | live (file) | shadow (file) | signature at |
|---|---|---|---|
| 0 | `0x1100` | `0x1400` | `0x11FD` |
| 1 | `0x1700` | `0x1A00` | `0x17FD` |
| 2 | `0x0D00` | `0x1D00` | `0x0DFD` |

The `'AMI'` signature makes the format self-sealing: the blank-record template at
`PRG $02FE00` ends in `AMI`, so a freshly formatted block passes on the next boot.

**The ASCII in the save file is not the save.** `$6000` is a *rendered text
buffer that happens to live in SRAM*: the game substitutes values into the ROM
format strings at `$8D77`/`$8D87` (`LV:`, `   2:`) and blits the result to
`$6000` through `$8A02: STA $6000,X`. `   2:------ LV:01` is the game's own
output. `STONE`/`POISONED` are a 16-byte-slot status table at `$9E2D` reached the
same way — so a save file that *looks* like text is mostly a screen buffer and a
few 3-byte party records.

The 1-byte sums at `$70F0-$70F3` are **not** part of acceptance. They only pick a
repair strategy when live and shadow disagree.

### 7.3 The engine is exonerated

```c
/* cyc_host.c:1399 */  save_load(save_file, 0);
/* cyc_host.c:1438 */  cyc_power_on(align);
/* hw_mapper.c:886     */
memset(hw_cart.wram, 0, prg_nvram ? prg_ram : sizeof(wram));
```

Crystalis's header byte `h[10] = 0x70` gives `prg_ram = 0` and `prg_nvram = 8192`,
so the memset clears **zero bytes**. The NVRAM sits at
`wram[prg_ram .. prg_ram+prg_nvram)`, so clearing the *volatile* prefix cannot
touch the battery region. **The ordering that looks like the bug is what makes it
safe, and no engine patch is warranted.**

MMC3 `$A001` is `wram_readable = (value & 0x80) != 0` and
`wram_writable = readable && (value & 0x40) == 0`. The game writes `$40` through
the `$6000` mirror (bank `$14`, `$8635`) to select PRG mode 0 and unprotect RAM;
RESET alone writes `$A001` with `$80`.

### 7.4 Three wrong turns, kept deliberately

1. **"The engine clears the first 4352 bytes."** The byte count came from
   `min()`/`max()` of a **sparse** set, which makes scattered survivors look like a
   contiguous prefix. Read as runs the shape is the opposite. The surviving 3,004
   bytes were scattered; the zeroed 3,840 were exactly `$7100-$7FFF`, which is the
   game's reformat, not the emulator's.
2. **"A sibling project has working saves, so this cannot be an engine bug."** The
   premise was false: Super Dodge Ball's header gives `prg_ram = 0`,
   `prg_nvram = 0`, `battery = 0`. It has no NVRAM at all and never creates a
   `saves/` directory. It is not evidence either way.
3. **Two tests that could not have worked.** An all-`0x5A` file is not a valid
   save, so a game that reformats a save it rejects produces exactly the confusing
   result that was read as "the emulator wiped it". And the behaviour comparison
   pressed **START**, which starts a new game whether or not a save loaded — it
   never exercised CONTINUE at all.

Also: a 1-frame *headless* run never calls `save_write`, so "the file came back
unchanged" after one frame proves nothing. Any such test needs a run long enough
to reach the exit write.

### 7.5 The cause, in full: block 2 is the position, and it is destroyed by design

**Block 2 holds the player's location.** Its shadow page 0 ends with a 9-byte
header written by `$BD1F` and restored by `$BD60`:

| SRAM | RAM field | meaning |
|---|---|---|
| `$7DF0` | `$6C` | **map / scene id** — three ROM tables index a 64-entry table with it |
| `$7DF1`,`$7DF2` | `$70`,`$90` | coordinate word 1, nibble-swapped: `($70>>4) \| ($90<<4)` (`$EB09`) |
| `$7DF3`,`$7DF4` | `$B0`,`$D0` | coordinate word 2, same packing |
| `$7DF5`-`$7DF8` | `$03C0`,`$03C1`,`$0421`,`$0620` | stat/index fields, semantics unresolved |
| `$7DFD`-`$7DFF` | — | `41 4D 49` |

**CONTINUE reads it.** `$C9DA` maps the save-service bank, calls `$BC06` →
`$BCDA` → LOAD, and LOAD ends with `JSR $BD60` — the exact inverse of the writer.
So the map id and both coordinates at the moment CONTINUE finishes come straight
out of `$7DF0-$7DF4`.

**And that is the region `$F1CD` → `$F219` overwrites on every cold boot**, with
the ROM template at `PRG $02FE00`. Template byte `$7DF0` is `$00` — and NEW GAME
at `$C961` does `LDA #$00 / STA $6C`. **The reformatted position is byte-identical
to a fresh new game's.** That is why the symptom is "drops me into the first
cave".

### 7.6 Why the integrity test cannot catch it

This is the elegant part, and it is the real defect.

`$F219` writes the template into *both* the live and shadow copies, and the
template's own bytes at `+$FD..+$FF` are `41 4D 49`. So `$F0A4`'s block-2 test —
"live == shadow, and the tail is `'AMI'`" — **passes on a freshly reformatted
block.** The game cannot distinguish a blank block 2 from a real one.

Worse, block 2 is the only block with **no redundancy machinery at all**:

```
SUM3  ($F26D):  71 74 77 7A 7D 7D     <- block 2 gets $7D only
COPY3 ($F298):  F0 60 | 71 74 | 74 71 | 77 7A | 7A 77 | 7D 7D | 7D 7D
```

Blocks 0 and 1 each get two-way checksums and a two-way repair. Block 2's two
COPY3 entries are `$7D00 → $7D00` — **self-copies, no-ops** — so a mismatch falls
straight to `$F216: JMP $F219` and reformats. And block 2's **live copy at `$6D00`
is never read by gameplay code at all**: the only readers of `$6D00-$6FFF` in the
whole ROM are the integrity compare itself. It exists solely to be compared
against.

### 7.7 Verdict

**This is the game's own behaviour and it would happen on real hardware.** The
guard that skips the block-2 destroy is a marker in NES work RAM at `$0182-$0184`
(`'U','S','O'`), which is not battery-backed, so it is gone after every power
cycle — exactly as it is here.

That is the complete answer, and it is a satisfying one: the emulator is innocent,
the save is written correctly and is read correctly, and the game deliberately
overwrites its own position data at every cold boot while an integrity check that
*looks* protective is structurally incapable of noticing.

Not worth "fixing" here — a mod that preserved block 2 would be deliberately
unfaithful. It is recorded so the symptom is never misdiagnosed as an emulator
bug again, which is what cost the most time in this section.

---

## 8. Sprite Behaviour: Crystalis Does Exceed the 8-Sprite Limit

The sibling project spent its whole first phase on sprite flicker and got
several real causes. Nothing was known about this cart — not that it flickers,
not that it does not — and the standing instruction was to **measure, not assume**.

### 8.1 Method

Sprite density per scanline, computed from the OAM in the co-simulation frame log
so it covers every one of the 2,895 compared frames. A sprite with OAM byte `Y`
covers scanlines `Y..Y+7`; `Y >= $EF` is parked and never displayed.

```bash
./build-cycle/nes_game ROM --frames 2895 \
    --input tas/vectors/crys_playthrough.input --ram-init zeros \
    --frame-log-at mesen --frame-log frames.bin
```

### 8.2 Result

Excluding frames 0–4 (power-on, where OAM holds a pattern fill putting all 64
sprites on scanline 0):

| | |
|---|---|
| gameplay frames measured | 2,884 |
| frames over the 8-sprite limit | **91 (3.16%)** |
| peak density | **19 sprites on one scanline** |

The over-limit frames come in exactly two runs:

| frames | count | peak |
|---|---|---|
| 1903–1910 | 8 | 10 |
| 2028–2113 | 86 | 19 |

At the worst frame the overflow is confined to **scanlines 107–113**, ten sprites
deep — the overworld just after the dungeon, with enemies on screen.

**So this cart does exceed the hardware limit, and will drop sprites on real
hardware.** That is the NES's 8-sprites-per-scanline rule doing its job, not a
defect in anything.

### 8.3 The engine models the limit correctly

`hw_ppu.c` implements it rather than approximating it:

- eight secondary-OAM slots and eight sprite output units (`spr_x[8]`, `spr_lo[8]`,
  `spr_hi[8]`), loaded across dots 257–320 eight dots at a time;
- `ppu.oam2_full` → `ppu.overflow = 1`, which is the `$2002` status bit;
- **the hardware sprite-overflow bug** — "the byte index steps along with the
  object index", `ppu.oam_addr += (ppu.oam_addr & 3) == 3 ? 1 : 5`;
- `ppu.eval_nine`, the ninth-object flag that gates that bug.

### 8.4 The overflow window is *not* where the two sides differ

Worth checking rather than assuming, because the co-simulation's OAM byte
divergence starts at frame ~1980 and overlaps these runs.

At frame 2080 — dead centre of the biggest overflow run — the two sides differ by
811 pixels (>64/255). If overflow handling were wrong, that would be one or more
**contiguous 8×8 blocks**. It is not:

```
bounding box   x 72..204,  y 50..191
in the overflow band (y 100..120)   23 px  (3%)
scanline spread                     50,51,52,...61  with 4-14 px each
```

811 pixels scattered over 140 scanlines, ~13 sprites' worth but **not** in blocks.
That is the general state divergence of §6.1a showing through, not sprite
overflow being handled differently. §8.5 tests that directly rather than leaving
it as an inference.

### 8.5 Does the engine pick the SAME eight sprites? Yes — measured

That was the last loose end on item 0, so it was measured rather than argued from
the code. **Restrict both renderers to the scanlines where more than eight sprites
overlap**, and split by whether the two sides held the same OAM that frame — if
the sprite *contents* differ, a correct evaluator still picks a different eight.

| | frames | overflowing lines pixel-identical | mean differing px per frame |
|---|---|---|---|
| **OAM identical** | 4 | **4 of 4 (100%)** | **0.0** |
| OAM different | 87 | 2 of 87 (2.3%) | 308.4 |

Four frames is a thin sample, so those four were re-measured two ways, to be sure
the comparison was not flattering itself:

| frame | overflowing lines | px differing **on those lines** | px differing on the **whole frame** | where the rest is |
|---|---|---|---|---|
| 1903 | 7 | **0** | 13 | y 191 only |
| 1906 | 7 | **0** | 11 | y 191 only |
| 1907 | 7 | **0** | 5 | y 191 only |
| 1908 | 7 | **0** | 5 | y 191 only |

**On the overflowing scanlines the two renderers pick the same sprites — zero
pixels.** The residual 5–13 pixels sit on a single unrelated scanline (y 191),
far from the overflow band at y 107–113.

The code agrees with the measurement: `hw_ppu.c`'s evaluator advances
`oam_addr = (oam_addr + 4) & 0xFC` — the next sprite in **OAM index order** — and
stops after eight via `oam2_full`, which is what hardware does: the lowest OAM
indices in range win. MesenCE is a closed binary here, so its behaviour is
established by this measurement rather than by reading its source.

**Sprite-evaluation order is not a source of divergence.** It was the one class
that could have mattered, and it does not.

---

## 9. MMC3 Scanline IRQ: Crystalis Uses It, and the Engine Models It

The open question was whether this cart drives the scanline counter at all. It
does, and it uses it for a mid-frame scroll split.

### 9.1 Static: 12 writes to each register, all in the fixed bank

Scanning all 32 × 8 KB banks for absolute stores to mapper control registers:

| register | stores | where |
|---|---|---|
| `$8000` PRG bank | 33 | banks `$14`,`$18`,`$1A`,`$1E`, … |
| `$8001` PRG bank | 27 | banks `$14`,`$18`,`$1A`,`$1E`, … |
| `$A000` mirroring | 1 (`STA`) + 1 `STX` | `$F2D3`, and a data-table false positive |
| `$A001` RAM protect | 1 | `$F2D8` |
| **`$C000` IRQ latch** | **12** | **all in bank `$1F` (the fixed bank)** |
| **`$C001` IRQ reload** | **12** | **all in bank `$1F`** |

### 9.2 The handler does a mid-frame scroll split

CPU `$F443`, the IRQ vector target:

The handler at `$F443` (listing omitted) pushes A/X/Y, switches banks via `$E000/$E001`, dispatches indirectly through `$0054`, counts down a delay loop, and at `$F45B` reads `$2002` to clear the latch, writes the split scroll to `$2006`/`$2005` mid-frame, and reloads the IRQ latch (`#$BC` minus `$57`) to `$C000/$C001` with the enable bit kept.

`#$BC` has bit 7 set and `$57 < $80`, so the value written to `$C000` keeps bit 7:
**the IRQ stays enabled** after the acknowledge. This is a status-bar / playfield
split — a horizontal line at a chosen scanline where the scroll changes.

### 9.3 It fires, and the engine is the one counting

`CYC_MMC3_TRACE=1` over 2,060 frames of the recorded playthrough:

```
total counter clocks traced : 488,456
IRQ assertions (out=1)      :  1,215
firing on                    :  scanlines 136..189, at dot 261
```

Dot 261 is inside the sprite-fetch phase (dots 257–320), which is where PPU A12
rises and where the MMC3 counter clocks. Scanlines 136–189 is the lower-middle
of the screen — exactly where a status bar would sit.

So the mechanism is live in this build, not theoretical.

### 9.4 The engine models it rather than approximating it

`hw_mapper.c` keeps `irq_latch`, `irq_counter`, `irq_reload`, `irq_enable` and
`irq_out`, clocks the counter off **PPU A12** (not a per-scanline approximation),
and distinguishes MMC3B/C from MMC3A in a documented comment. `$C001` clears the
counter and sets reload-on-next-A12; `$E000` acknowledges. There is also
`CYC_MMC3_TRACE`, whose comment records that the A12 sample point was checked
against the oracle and is diffable per clock.

**The real proof is the co-simulation.** An IRQ-driven mid-frame scroll split is
extremely sensitive to latch timing: get the A12 sample point or the reload
semantics wrong and the split lands on the wrong scanline, which is plainly
visible. The pictures match MesenCE across all 2,895 compared frames (§6), and
97.7% of frames have CIRAM within 16 bytes. **The IRQ timing is therefore
validated by the oracle, not merely implemented.**

### 9.5 One documentation error found on the way

AGENTS.md claimed the ROM contains "exactly one `STA $A000`, at `$B2D3`". The
count is right — one, across all 32 banks — but the address is not. It is at
**`$F2D3`**, in the fixed bank, preceded by `LDA #$01` exactly as described. The
bytes at `$B2D3` are `FF FF FF`, not an instruction. A second candidate,
`STX $A000` in bank `$0E`, sits inside a table of paired constants and is a
disassembly false positive.

---

## 10. The Second Playthrough, Co-Simulated: the Shop, the Save, and a Restart

The first session (§6) covered title, dungeon, overworld and town. This one adds
a **shop purchase, equipping, a save, a death, and a reload via CONTINUE** — the
paths nothing had compared. 14,434 frames, 712 input steps, 5,020 frames with a
button held. The vector is tracked at `tas/vectors/crys_playthrough2.input`.

### 10.1 It diverges more than the first, and that is the finding

| | session 1 | session 2 |
|---|---|---|
| frames | 2,895 | 14,434 |
| RAM alignment chosen | **k=+1** | **k=0** |
| CIRAM byte-exact | 37.5% | **77.8%** |
| CIRAM within 16 bytes | 97.7% | 93.1% |
| RAM byte-exact | 6.6% | **0.1%** |
| OAM byte-exact | 47.5% | 24.0% |

Two things stand out.

**The frame alignment is not a stable property.** Session 1 picked `k=+1`; this one
picks `k=0`, for both the RAM and the picture. The same two emulators, the same
ROM, the same harness. That is further evidence for §6.1a: the offset is a
sub-frame sampling phase, not a fixed indexing convention.

**Byte-exactness decays with run length**, which is exactly what §6.2a predicts
for a game this timing-sensitive — a 1-frame input delay is visible from frame
320, so a fraction-of-a-cycle difference accumulates over ten thousand frames.
Session 2 is five times longer and contains a full game restart.

### 10.2 The picture, which is what matters

Cycle frame N against Mesen frame N, threshold >64/255, 1,085 gameplay frames
from 2400 to 13,240:

| | |
|---|---|
| **median** | **15 px** (0.024% of the screen) |
| 90th percentile | 274 px (0.45%) |
| exactly zero | 189 of 1,085 |

By region, mean differing pixels per frame:

| region | mean px | % of screen |
|---|---|---|
| dungeon | **12.9** | **0.02%** |
| overworld | 1,608 | 2.6% |
| town / shop / equipment | 1,589 | 2.6% |
| after the restart | **78** | 0.13% |

The means are skewed: only **6.8%** of gameplay frames exceed 500 differing
pixels, and those are **scene transitions**, where a fraction of a frame of
offset puts a completely different image on screen. The shop and equipment
screens — checked directly at frame 11000 — are **identical**.

### 10.3 Two windows where the sides are genuinely out of step

Frames ~13,255–13,320 (death) and ~13,700–13,720 (restart) differ by up to 91% of
the screen. Sampling the black level through that window makes it plain: the
cycle side goes fully black **about twenty frames before** Mesen does.

A shift reconciles them locally:

| cycle frame | vs mesen frame | differing px |
|---|---|---|
| 13,320 | **13,340** (k=+20) | **172** |
| 13,700 | 13,680 (k=−20) | 479 |

But **no shift holds afterwards**: over 13,760–14,430 the best alignment is
`k=0` (mean 78 px) and `k=−20` gives 7,221 px. So this is **not** a persistent
offset and not a rendering fault — the two sides desynchronise through a timed
sequence, a local shift happens to match while the fade is flat, and then they
re-converge and stay in step.

### 10.4 What this adds

The shop, the equipment menus, the save routine, the death sequence and a full
restart have now been compared against the oracle, and the picture agrees. The
byte state diverges progressively, exactly as it does over the shorter session,
and every class of that divergence is the one §6.2 identified: counters sampled
a fraction of a cycle apart.

The accuracy claim now covers **two independent routes of 2,895 and 14,434
frames**, and both of them pass on the picture. Neither is byte-exact past ~frame
200, and on the strength of §6.2a that is not an attainable goal for any two
independent implementations of a game this timing-sensitive.

---

## 11. The Game Reads Uninitialised RAM — What That Means for a Third-Party TAS

Asked directly: if a published full-playthrough TAS were downloaded, could it be
replayed against this game, or does the game's RNG have to be pre-seeded to match
the vector? **The power-on RAM has to match.** Measured, not assumed.

### 11.1 The experiment

Same recorded vector, same 14,434 frames, three power-on RAM states:

```bash
for m in zeros pattern ones; do
  ./build-cycle/nes_game ROM --frames 14434 \
      --input tas/vectors/crys_playthrough2.input \
      --ram-init $m --shot-every 200 --screenshot tmp/$m_%05d.png
done
```

At frame 8000:

| `--ram-init zeros` | `pattern` | `ones` |
|---|---|---|
| outdoors in the town, **20 gold** | status menu open, **0 gold** | status menu open, **0 gold** |

Three completely different playthroughs from identical inputs. Divergence starts
early and never recovers: `ones` differs from frame 800, and from frame ~3000 all
three are 30,000–50,000 pixels apart — whole different scenes, not a sprite.

### 11.2 It is not (only) an RNG roll

The mechanism is **branch decisions reading RAM the game never initialises**:

- the character-naming screen's prompt text does not render at all under `ones`;
- an NPC picks a **different conversation** (`Oh, it's you. I'm sorry I ran from
  you when we first met`) under `ones`.

Once one decision goes the other way, the scripted inputs mean something
different — the same `START` opens a menu instead of entering the world — and the
run diverges permanently. The dungeon at frame 2000 of the *first* playthrough was
identical across all three modes, so dungeon layout is not obviously affected;
it is the UI and dialogue branching that is.

### 11.3 The trap this exposes in our own tooling

`--ram-init` **defaults to `pattern`** (`hw_machine.c`: `CycRamInit cyc_ram_init
= CYC_RAM_PATTERN`), and every vector in this repository was recorded and is
replayed with `--ram-init zeros`. So:

> **Replaying any tracked vector without `--ram-init zeros` produces a different
> run.** The flag defaults to the one state we never use.

MesenCE is already pinned to match (`Nes.RamPowerOnState = AllZeros`), so both
sides of the co-simulation agree — but only because both were configured to.

### 11.4 What a downloaded TAS would need

| | state here |
|---|---|
| `.tas.json` fields | `source`, `rom_md5_headerless`, `mask_map`, `frames` — **no RAM state** |
| `run_tas.py` | hardcodes `--ram-init zeros` on the cycle side |
| `--ram-init` accepts | `zeros`, `ones`, `pattern` only — **no arbitrary blob** |
| `--load-state FILE` | exists, but resumes at the state's frame rather than setting frame-0 RAM |

So a third-party vector replays only if it was recorded under one of those three
modes. Otherwise the harness needs to carry a power-on RAM image — which means
adding it to `.tas.json`, feeding it to the cycle backend (a frame-0 savestate is
the likely route, since `--ram-init` takes no blob) **and** to MesenCE, whose
`Nes.RamPowerOnState` only offers its own named modes.

**Nothing here affects the two recordings in this repository.** Both were made with
`--ram-init zeros` and are always replayed with it, which is why they reproduce
and why the co-simulation matches.

---

## 12. Published Full-Playthrough TASes Exist — and None of Them Are Replayable Here

§11 asks whether a published TAS could be used. It exists; three of them, all on
TASVideos submission `207G`, all genuine NES, all **100% (baseline, to the
ending)**. None is usable as a co-simulation vector against this project, for
three independent reasons. The movie files stay in `/tmp` — third-party, not
redistributable — so the URLs and hashes are recorded here instead.

| | frames | author | format | emulator | published |
|---|---|---|---|---|---|
| [1997M](https://tasvideos.org/1997M) | 146,667 | TheAxeMan | `.fm2` | FCEUX 2.1.5 | 2012-03-20 |
| [1322M](https://tasvideos.org/1322M) | 189,868 | tmont | `.fcm` | FCEU 0.98.16 | 2009-07-18 |
| [348M](https://tasvideos.org/348M) | 157,115 | TheAxeMan | `.fcm` | FCEU 0.98.12 | 2005-05-26 |

All three target `Crystalis (U) [!]` (No-Intro, payload CRC32 `1335CB05`).

### 12.1 Not one of them carries an initial RAM state

1997M's `.fm2` header, dumped directly — every RAM-related key is **absent**:

```
version 3 / emuVersion 21040 / rerecordCount 425853 / romFilename "Crystalis (U)"
romChecksum base64:3aNAJZZqI66FTXlHoxd/Vw== / guid 6BA6B21E-... / port0 1 / FDS 0
ABSENT: RAMInitOption, RAMInitSeed, saveram, savestate
```

The `.fcm` files are different — they wrap an FCEUX `FCS` savestate, and that
savestate's `SFCPU` chunk carries 2048 bytes of WRAM. Both were extracted:

- **1322M**: `00 00 00 00 FF FF FF FF` repeated 256× (1024 zeros, 1024 `$FF`),
  `PC=0000 A=00 P=00 X=00 Y=00 S=00`. This is FCEUX's *default* power-on fill
  (`FCEU_MemoryRand`, `RAMInitOption 0`: `v = (x&4) ? 0xFF : 0x00`), so it carries
  no information beyond "FCEUX's default".
- **348M**: `PC=$C900 P=22 X=$FF Y=02 S=$FF`, 933 non-zero bytes, 93 distinct
  values — a **mid-game** state. 348M is not replayable from power-on at all.

Note also that FCEUX's own `convert_fcm` **discards** the savestate, so converting
`.fcm` → `.fm2` destroys the initial RAM.

### 12.2 Neither side of this harness can express that RAM

| | available values |
|---|---|
| `nes_game --ram-init` | `zeros`, `ones`, `pattern` |
| MesenCE `Nes.RamPowerOnState` | `Random`, `AllZeros`, `AllOnes` |

FCEUX's `0000FFFF` pattern is in neither set. Injecting it would need a new
engine capability (an arbitrary WRAM image, most plausibly via a frame-0
savestate) on the cycle side **and** a MesenCE change, because its enum has no
such member.

### 12.3 Our ROM is a different dump, and the difference is localised

Payload CRC32 `BBE393DB` (ours) vs `1335CB05` (the TAS ROM). The
`crystalisdisassembly` repository publishes a partial disassembly (PRG banks
`$0`–`$4`, `$F`, CHR bank 0) whose header is iNES **1.0**, so it is very likely
from the retail dump — though it never says. The hand-annotated
`crystalis-randomizer/crystalis-disasm` was likewise consulted for
layout/geometry (§23 in `widescreen.md`); neither repository is vendored or
quoted beyond addresses and facts — see `NOTICE.md`. Its `.byte` blocks carry explicit
`Offset` markers and a `CDL Confirmed` / `CDL Unknown` distinction, so it can be
compared byte-for-byte without assembling it. Against our ROM:

| region | traced bytes | matching | |
|---|---|---|---|
| PRG `$0`–`$4` | 81,920 | **81,920** | **100.00%** |
| PRG `$F` | 3,553 | 2,964 | 83.42% (first diff at region `0x0864`) |
| CHR bank 0 | 4,043 | 260 | 6.43% |

**83,138 of 89,516 traced bytes (92.86%) match.** So the two dumps share the
80 KB of map/screen data exactly, differ slightly in the main code bank, and
**differ in CHR** — checked against all 16 CHR banks, whose best alignment scores
16.25% (bank `$7`), i.e. noise. Different tiles, same game logic.

### 12.4 Decoding `.fm2`, and what happens when you replay one

The format is owned by **`tools/tas/fm2_to_tas.py`**, which already encodes all of
this — use it rather than re-deriving. The two things that are easy to misread,
both confirmed independently here:

- each frame is one line `|commands|P1|P2|...|` — **the first field is a
  bitmask of power/reset commands, not a frame counter**. Frame number = line
  index. 1997M has 146,667 lines and exactly one power cycle, at record 21,674
  (the tool flags it).
- the port field is an **8-character bit string, MSB-first**, not hex. Each
  character occupies exactly one index (verified: no character appears at two
  indices):

  | index | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
  |---|---|---|---|---|---|---|---|---|
  | char | `R` | `L` | `D` | `U` | `T` | `S` | `B` | `A` |
  | bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |

  `T` is Start because `S` is taken by Select. This is exactly our `mask_map`,
  which is why the conversion is lossless: the committed tool's 46,651 state
  changes are **identical, line for line**, to a hand-written parse of the same
  file.

Replayed on our build — the `.fm2` is third-party and is **not** in this repo, so
it has to be fetched first (§12.6):

```bash
venv/bin/python3 tools/tas/fm2_to_tas.py \
    /path/to/Crystalis-TheAxeMan.fm2 tmp/tas1997/1997M.tas.json
venv/bin/python3 tools/tas/run_tas.py --tas tmp/tas1997/1997M.tas.json \
    --frames 6000 --out tmp/tas1997/run --skip-meson --shot-stride 250
```

**The game plays the attract loop** — title (2250) → story intro (2500–3750) →
title again (4500) → intro again (5000) — because 1997M's first START is at frame
**217** while our title screen does not appear until ~2250. The two timelines do
not line up at offset 0.

Correlating the movie's per-frame button stream against our recorded playthrough
to hunt for a constant shift found nothing (13.8% agreement, flat across every
offset), but that is **not evidence either way**: they are two different routes,
so there is no shared signal to align on. **Whether some constant shift makes a
TAS track this ROM was not determined** — that needs a search over shifts, and
§12.2 blocks it anyway.

### 12.5 What the TAS *is* good for

The repository also publishes a Mesen CDL, 393,216 bytes — one access-flag byte
per payload byte. A single full playthrough touches:

| | |
|---|---|
| PRG banks touched | **16 of 16** (75.8%–99.7% of each) |
| whole payload touched | **357,208 of 393,216 = 90.8%** |

That is a usable map of where a full route goes, and it is the one reason to keep
these files. **It cannot yet be compared against `src/cycle_seeds.txt`**: our
seeds are *instruction addresses* under the cycle backend's own bank numbering,
which differs from the file's 16 KB PRG bank numbering, and mapping one to the
other is the documented trap in AGENTS.md. That mapping is unresolved.

### 12.6 Provenance, and why the files are not here

Retrieved 2026-10-17. **Not committed** — these are other people's work product
and not ours to redistribute. Nothing below lives in this repository, and no
command in §12.4 depends on a path that only existed on one machine:

```
d7ad1f2876abcc809884a5147757b6acddec3ba59ea2b94669fe587507bbc14e  Crystalis-TheAxeMan.fm2
804b325979b0f589b8d0048bbeb630e4f5acc9d8819a265605fad8919dbbf31b  crystalis1-tmont.fcm
efcec3ccb526ef076a32f8fec9e35420ab9d87904d6d02c63b8a595f30db7cac  crystalis.cdl
```

Fetch from the cited pages and **check the hash** — that is what makes these
measurements checkable without the files. Sources: <https://tasvideos.org/207G>,
submission `3463S` → <https://tasvideos.org/1997M>, author's mirror
`github.com/TheAxeMan301/crystalis-tas`, disassembly
`github.com/crystalisdisassembly`. No license file accompanies the movie files;
they are cited and linked, never re-hosted.

**Nothing in this project depends on them.** The two recorded playthroughs in
`tas/vectors/` remain the reproducible ground truth.

---

## 13. Not Yet Measured

Written down so the gaps are visible rather than assumed away.

| | Why it matters | Plan item |
|---|---|---|
| ~~Co-simulation past one playthrough~~ | **Done** — §10 covers the 14,434-frame second route (shop, equipment, save, death, restart). Picture median 15 px differing over 1,085 gameplay frames | — |
| ~~Input reaching the guest~~ | **Now measured** — `START` at frame 2400 leaves the title; the naming keyboard at ~5400 is skipped with `START` (§6). Two recorded sessions confirm it | — |
| ~~Sprite behaviour~~ | **Now measured** (§8) — Crystalis exceeds 8 sprites/scanline on 3.16% of gameplay frames, peak 19. The engine models the limit and the overflow bug, and it is not a source of divergence | — |
| ~~Which 8 sprites win on an overflowing line~~ | **Measured** (§8.5) — with identical OAM the overflowing scanlines are pixel-identical to MesenCE. Evaluation order is in OAM index order, as on hardware | — |
| ~~MMC3 scanline IRQ~~ | **Now measured** (§9) — the game uses it for a mid-frame scroll split, 1,215 assertions over 2,060 frames on scanlines 136–189. The engine models it and the oracle validates the timing | — |
| ~~What block 2 holds~~ | **Mapped** — it is the player's map id and two coordinate words, destroyed by the game every cold boot by design (§7.5-7.7) | — |
| ~~Whether a map exceeds 256 columns~~ | **Measured, and YES** (§19, §20) — the map is **wider** than the nametable and the game **streams** its columns through the 32-column window as the camera walks, one column every four frames, one tile of travel, in the direction of travel (§19.2). The nametable itself cannot be wider — `ciram_index()` drops the horizontal page bit on reads *and* writes, and the screen builder's destination stride is hard-coded 32 — but **that is the window's shape, not the map's width**. §18 read it the other way, from a run whose camera stood still | — |
| ~~Whether the map is wider than the camera clamp~~ | **The question is void** — the camera range is a statement about the window (§4.8 mistake 3). The map's width came from the game's own **writes** instead (§19.2) | — |
| ~~Which areas pan~~ | **The town does**, the cave does not: its camera is 0 for all 501 frames from 2,000 to 2,500, with 339 nametable bytes changed in total across the span. It no longer decides anything: the map's extent is what the game has drawn, and it is the same at every aspect (§20.5) | — |
| **How long an anchored replay stays the same machine** | **Tooling exists, the gate goes green, the horizon is unmeasured** — 3 captures, 0 differing guest bytes at 9 frames past the anchor, all three anchored on the title screen. The sibling found the onset content-dependent, so no frame count is written down (§16.2) | 8 |
| **Per-line fetch record vs the drawer** | **Measured as wrong; the mechanism is not established** (§4.11.1). `cyc_render_line_scroll_y()` reads **+3 coarse rows on 144 of the 192 playfield lines** on this cart — 24 world pixels, varying by line, so no single offset fits. `CRYS_TRACE`'s y column reads through it and is therefore not evidence about vertical extent; the town walk's vertical answer came from pictures instead. The narrow `capture_line()` fix is scoped but unverified | 6b |
| **Whether the per-line fetch record is usable by a compositor** | **Measured as wrong, and the shipped feature does not use it** (§4.11.1, §20.9). The engine records `ppu.v` at dot 1 while the tile a line shows was prefetched at dots 257–320 of the line before; on a frame-splitting game the two disagree by **+3 coarse rows on 144 of the 192 playfield lines**. The map model reads the vertical accessor only for a frame-to-frame **difference**, where a constant error cancels, and identifies the map's lines by the **horizontal** accessor instead, which is sound | 6b |
| blargg CPU suite on this engine | A statement about the engine, not about Crystalis. Protects a future submodule bump. **Ask before running** | 3 |

Six that were on this list are now **measured**: co-simulation (§5, §6, §10),
the world's horizontal extent (§4.7),
native coverage after seeding (§3), input reaching the guest (§6), sprite
behaviour (§8) and the MMC3 scanline IRQ (§9). One is **settled rather than
open**: whether the generated C can grow without bound — 10,307 roots took it
from 252 KB to 5.7 MB across 22 files, and the binary from 4.10 MB to 7.44 MB,
which is affordable and has a clear ceiling in the number of instructions the
cart actually contains.

---

## 14. Tooling and Infrastructure Notes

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

## 15. Open Questions About This Cart

> **Superseded in part:** the RNG question is answered in §6 (it did not
> materialise) and the vertical-split question in §9 (the MMC3 IRQ handler
> does the split). Kept as the record of what was open when written; the
> live list is [`plan.md`](plan.md).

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

## 16. Save-State Anchors: a Capture You Can Come *Back* To

`tools/play_record.sh` records what the guest read, so a played session can be
replayed. A vector carries the **inputs to** a run, not the run. Crystalis rolls
its dungeons and loot from an RNG in RAM, and AGENTS.md carries a standing
warning that a headless replay of a recorded windowed vector may not reproduce it.
So a capture now also writes a **save state**, which pins the machine — and the
RNG with it.

Added from the sibling project's `tools/state/`, rebased onto this ROM. **No
number below is inherited**; AGENTS.md's rule is that the sibling's findings are
not fact about this cartridge, and the state size alone shows why: **449 508 bytes
here**, against 449 508 there *only because the sibling's mods are also on*, while
a mods-off state on either cart is 326 548.

### 16.1 The engine half, headless, and it is exact

```
./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" --frames 60 \
    --ram-init zeros --save-state 59:tmp/x/a.bin          -> header frame 60
./build-cycle/nes_game ... --load-state tmp/x/a.bin --frames 62 \
    --save-state 61:tmp/x/b.bin
./build-cycle/nes_game ... --frames 62 --save-state 61:tmp/x/c.bin
cmp tmp/x/b.bin tmp/x/c.bin                                -> identical
```

Three facts fall out and all three are load-bearing elsewhere:

- **`--save-state M` saves after frame M ran**, so the header carries **M+1**.
  Window frame F is therefore headless `--save-state F-1`. That off-by-one is the
  single thing a comparison of two states has to get right, and it is why
  `state_anchor.py` records `probe_mem_frame` rather than leaving it to be
  recomputed downstream.
- **A state *is* the machine** — load and continue is byte-identical to never
  stopping.
- **`--frames` after `--load-state` is the total**, not the frames after the load:
  the state carries the host's frame counter (`s_loaded_frame = cyc_ring_frame`).

### 16.2 The gate, through a real window

Three captures, all 2,600 frames, `CRYS_ANCHOR=2400 CRYS_ANCHOR_PROBE=9`,
widescreen on, run under `xvfb-run`, each replayed with the command
`play_record.sh` printed and then asked with `state_check.py`:

| | capture 1 | capture 2 | capture 3 |
|---|---|---|---|
| Asked for frame 2400 | **saved at 2403** (3 late) | **saved at 2405** (5 late) | **saved at 2405** (5 late) |
| Probe | 2412, 9 past the anchor | 2414, 9 past | 2414, 9 past |
| Guest chunks at +9 | **0 differing** | **0 differing** | **0 differing** |
| Mod records at +9 | 0 differing | 0 differing | 0 differing |
| APU at +9 | 13 bytes | 14 bytes | 14 bytes |
| `state_check.py` | MATCHES | MATCHES | MATCHES |

Capture 3 carried `CRYS_EXTRA="--crop game"`, so it covers the
flag-reaches-the-replay path too.

**The window's frame counter is the only trustworthy frame number**, and the lag is
not a constant: the same request on the same ROM landed 3 frames late once and 5
twice. A `ping` and the `save_state` after it are a host loop apart, so
`anchor.json` holds the frame the **server reported** and every later number is
derived from that.

**None of this is a horizon.** Three captures, one gap, and every anchor landed on
the **title screen** — not the game doing anything interesting. In the sibling
project the onset was content-dependent: a scripted capture had drifted where a
played session had not, at the same gap. Open, and in plan item 8: how far an
anchor holds, and whether a panning map or gameplay behaves differently.

### 16.3 The APU is a scope decision, and its number is three samples old

`APU  ` differed by 13, 14 and 14 bytes while **every** guest and mod chunk was
identical in all three. It is reported and is not fatal because it is the one chunk
no measurement in this project reads — an argument about scope, not a claim of
equivalence. Three captures is not a bound, and the sibling's 15–24 bytes on the
same engine revision at the same gap says the figure is cart-shaped. Watch it; do
not cite it.

### 16.4 A 122 952-byte chunk that makes the gate lie if you forget one flag

The discovery worth keeping. Walking the chunks showed why a replay's state was
the wrong size:

```
CPU 20  HW 2072  TIME 8  CART 133720  PPU 4656  PICI 122880  PICL 1440
PICB 61440  APU 132  TRAC 12  HOST 40  MOD 122952  END      -> 449508
```

The window's state carries a `MOD ` chunk (`cyc.background`, one of the engine's
own, **not** ours) that a headless replay has no source for, because the two hosts
disagree about mods in a way nothing surfaces until it does:

- the **window** reads `<exe dir>/mods` unconditionally and has **no flag** to
  point it anywhere else (`cyc_sdl.c`: `exe_path(mods, …)`);
- the **headless** host reads nothing at all unless given `--mods-root`
  (`cyc_session.c`: `if (!root) return true;`).

So a capture runs with whatever `build-cycle/mods/state.toml` selects, a bare
replay runs with no mods, and the gate reports `DIFFERENT SIZE` on **every**
capture — a red that means "not configured alike" and reads as "the anchor
drifted". Measured on both sides: **449 508 with, 326 548 without, a difference of
122 960** — the 122 952-byte chunk plus its 8-byte tag/length header. Both numbers
are right answers to different questions and only one of them is the file size,
which is why the chunk listing above says 122 952 and every "how much short" claim
says 122 960.

`play_record.sh` therefore snapshots the catalog to `mods/` in the capture
directory and puts `--mods-root` on every replay command it prints. This is the
sibling's `SDB_MODS` copy arriving by a different route: its capture passes
`--mods-root` too, but that is a flag *the window accepts there*, and here the
window accepts none — which is why this needs saying rather than copying.

### 16.5 The window config, and why it is no longer derived

The script used to `sed` three keys out of `build-cycle/config.ini` into the
capture's copy, inheriting everything else — and that file is owned by the
launcher and rewritten by it and by the in-game menu (`cyc_sdl.c` `save_settings`
on exit and on every menu change). So a capture was a function of shared mutable
state that nothing in the capture recorded.

On this checkout the derived config was worse than theoretical: the shipped
`build-cycle/config.ini` carries **`WindowScale = 3`, `Fullscreen = 1`,
`HdPackEnabled = 1`**. The first two the `sed` corrected; the third it did not
know about, and it is the one that alters the captured image directly. No HD pack
is installed here so it cannot bite yet — which is exactly why it is worth closing
rather than noting.

The config is now **written from scratch** — `WindowScale`, `Fullscreen`,
`IntegerScale`, `LinearFilter`, `HdPackEnabled` — and the host fills in the other
81 lines on exit, so the capture records the complete machine rather than the
handful of keys somebody remembered to pin. `Player1Source` needs no entry at all:
`cyc_bindings_default` (`cyc_input.c:47`) already sets `source[0] = 1`, so the
old "a config that loses Player1Source records the whole session on port 2" trap is
closed by construction.

**Two consequences.** `build-cycle/config.ini` is no longer a prerequisite — a
capture works with it deleted. And **there is no `VSync` key**, because the
engine at this pin has no such setting: `grep -rn VSync runner/cyc/` matches only
SDL2's own headers. The old `sed` carried a line for it that never matched a key,
so it pinned nothing while looking like it had. Do not add it back on the
assumption that a line in a file is a setting.

Behaviour-preserving, checked rather than argued: old derivation against new, same
vector, 40 frames at `--present-every 1` — **40 of 40 PNGs byte-identical**,
518×222 both, and the *only* differing key between the two configs is
`HdPackEnabled`. That is the honest scope of the claim: identical output on this
machine because no HD pack exists. The change removes a dependency; it does not
change a picture today.

---

## 17. Prior Art Consulted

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

---

## 18. A Played Walk Through the Whole Town, and What It Settles

Measured 2026-10-19. This is the first measurement in this file made from a
**played session walked specifically to answer a question**, rather than inferred
from pictures, a camera register, or a nametable. It settles §4.7 and §4.10, and
it retracts four claims — two of them mine, from the same session.

### 18.1 The capture

```bash
CRYS_TRACE=2 CRYS_SHOT_EVERY=5 CRYS_SCALE=2 \
CRYS_ANCHOR=4000 CRYS_ANCHOR_PROBE=9 tools/play_record.sh town_walk
```

3,864 frames, 105 input steps. Town entered ~2336; the walk covers the town in
both axes — `LEFT` 2494–2735, `RIGHT` 2739–2836 and 3011–3211, `UP` 2827–2933,
`DOWN` 2402–2461 and 3125–3143 — and leaves north at ~3700.

`play_record.sh` hardcoded `CRYS_TRACE=1`, so the per-frame CSV was unreachable
through it. Changed to `${CRYS_TRACE:-1}`; the default is unchanged.

**`CRYS_SCALE=2` makes the captured PNGs 512x480.** Every tool that assumes
256x240 reports distances in the wrong units rather than failing, which is how
`tools/world_camera.py` first returned a 1,647-column world.

### 18.2 The screen builder is not `$C67D`

§4.10 calls `$C67D` "the game's screen builder". **It is not.** It is an
**8-descriptor** VRAM blitter whose source is an 8-bit index into the 256-byte
window at `$6000`, and over a 14,434-frame playthrough it fired only at frames
1294, 1311–1317, 2444–2451, 5172 and 5328–5333 — always 24–48 bytes per frame,
the water and torch animation. **It never drew the map.** The entry count is 8,
not 32: `$0A` advances by 4 masked with `$1F`, the free-slot search scans eight
slots, and reset marks `$6200`–`$621F`.

> **RETRACTED — see §20.6.2.** "It never drew the map" was measured on a
> playthrough **whose camera does not move for most of its length**, so of course
> the map was not being streamed. On a run where the camera walks, the blitter
> fires **every four frames** and it is exactly what puts the map's column into
> the nametable: the live descriptor at frame 2382 named a destination of one
> nametable column, a **length of 30** (the map's height) and a source in the
> `$6000` window, which is refilled from a ROM table at `$A77C`. The entry count
> of 8 and the source's being an index into the window are still right.

The real builder is a **rectangle drawer** at 4 KB bank `$24`, PRG `0x241F0`
(CPU `$81F0`), reading a self-describing ROM block:

```
+0  lo } pointer to +2
+1  hi }
+2  W    width in tiles
+3  H    height in rows
+4  ...  W x H tile bytes, each added to $06FE at draw time
```

The drawer's inner loop (listing omitted) reads W and H through `($8E),Y`, adds the per-screen offset `$06FE` to each tile byte before writing `$2007`, advances the source by W per row, and decrements the row count at `$73`.

**The destination stride is hard-coded `$20` = 32.** A row wider than 32 tiles
would spill into the next nametable row, so the drawer cannot express one.

**THE BANK TRAP, and it invalidates every fixed-bank disassembly taken from the
old offset formula.** `$C67D` is *below* `$E000`, so it is in a switchable bank:
8 KB bank `$1E`, 4 KB banks `$3C`/`$3D`, PRG `0x3C67D`. Established three ways —
only that bank yields coherent code at that offset across all 32; `cycle_seeds.txt`
records the recompiler observing `4k:3C:C67D` executing; and the game's own
`$F472: LDA #$BC / SEC / SBC $57 / STA $C000` selects it.

`tools/dis65.py` with the offset formula `AGENTS.md` documented decoded this
bank to garbage. **That formula is valid for `$8000`–`$BFFF` only.** `$F443` at
the correct fixed-bank offset is `48 8A 48 98 48 8D` — the IRQ handler of §9.2 —
and at the documented one it is `EE 28 00 00 EF 30`. It decodes into plausible
instructions, which is how a wrong offset gets believed. Both correct forms are
in §4.12; `AGENTS.md` carried the broken one and now carries all three.

### 18.3 The town's block, and the SRAM that does not hold it

Traced with a per-`$2007`-write probe reading the drawer's own variables at the
town build:

| | |
|---|---|
| writing PC | `$8230`, 100% of the sweep |
| destination | `$2000`–`$23FF`, one contiguous run of 1024 bytes |
| `$72` row width | **`$20` = 32**, identical on all 32 rows |
| source pointer | `$99D4` → `$9DD4`, stride exactly `$20` |
| block at PRG `0x259D0` | `D2 99 20 20` — pointer `$99D2`, **W = `$20`, H = `$20`** |
| `$99D4` + 1024 | the **next block's header**, `D6 9D 1A 0A`, a 26 × 10 UI strip |

The 16-byte sequence at PRG `0x259D4` occurs **nowhere else in the 256 KB PRG**.
Across a 14,434-frame playthrough the width byte took the values 12, 26, 28, 30
and 32 and **never exceeded 32**; the only 32-tall blocks are map screens.

**The 8 KB battery holds no screen.** Mid-town, ~1 KB is live: a 256-byte HUD
tile window at `$6000`, 64 attribute bytes at `$6100`, 32 palette slots at
`$6140`, the 8 descriptors at `$6200`, a flag array at `$6300`, inventories at
`$6400`, and the three save blocks. `$6500`–`$6CFF` holds two live bytes.

### 18.4 The second nametable page is empty

```
F02400 page1 $2400-$23BF distinct tile indices = 1
   row 0: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 ...
```

**One distinct tile index across all 960 bytes: tile `$00`, uniformly.** There is
no town content in the second physical page. This is the load-bearing negative: a
vertical pan crossing coarse-Y 29 toggles page bit 11 and would display *this*,
not more town.

### 18.5 What the game writes while the camera moves — and what it does not

Every `$2007` run of ≥32 bytes, over the walk:

| | |
|---|---|
| runs into `$2400`–`$27BF` | **0** |
| runs into `$2000`–`$23BF` | 55, all exactly 32 bytes: **one nametable column** |
| runs into `$23C0` (attributes) | every ~8 frames |
| destination sequence | `5,4,3,2,1,0,29,28,…` — descending, wrapping, later reversing |

The writes are column-sized and in address order, which is the shape of the
drawer. They are **not camera-driven**: at frames 2866–2969 the game writes
columns 5 down through 16, with a wrap, while the playfield scroll sits
**pinned at 113**. A streaming renderer writes a column *because* the camera
brought a new one into view. This one writes while the camera stands still.

**So the game repaints page 0 periodically and does not stream the map as you
walk. There is no wider world.**

> **RETRACTED — see §19.2.** This conclusion was measured on the **wrong run**:
> the second playthrough's camera does not move for most of its length, so of
> course the game was not streaming anything — there was nothing to stream. On
> a run where the camera **does** walk, the game writes exactly one nametable
> column every four frames, one tile of travel, in the direction of travel.
> **The map IS streamed, and it IS wider than the screen.** The measurements
> above are sound; the generalisation from them was not.

### 18.6 What the pictures do say

Adjacent-frame alignment over the walk is **1.19 mean absolute difference at
(0,0)** — essentially exact — and every step is ±10 px, the camera's 2 px/frame
over the 5-frame screenshot stride. The town pans smoothly and continuously in
**both** axes with no discontinuity anywhere in 970 frames.

That is nesdev's "Unlimited Bidirectional" class — Crystalis, Castlevania II,
Battletoads and Final Fantasy are listed together — and it does **not** mean the
map streams. It means the game scrolls freely in both axes *within one page*,
using the vertical page bit this board's mirroring does wire. Horizontal mirroring
gives a 32×60 tilemap; the town uses the first 32×30 of it and pans inside it.

### 18.7 Four retractions, three of them mine and all from this session

**1. "264 columns by 237 rows."** From a shift-chain over the walk. **Withdrawn.**
The chain failed its own end-to-end check: endpoints 910 frames apart do not
align at any shift. The town's stone-wall texture is vertically periodic, so
adjacent steps matched equally well at aliased offsets, and a 75-px bias in the
index arithmetic accumulated without limit. Adjacent-frame continuity (§18.6)
survives; accumulated extent does not.

**2. "237 rows ≈ the 32×60 tilemap."** Built on 1. The real vertical room behind a
222-row window in a 240-row page is **18 rows = 144 px** — which is what the
2406 → 2451 pair actually shows, and all it needed.

**3. "Your walk showed more of the town, and it did not load a separate map."**
**Wrong, and it was mine to say.** The continuity half was sound; I read the
drifted chain as the magnitude. You walked a one-screen town and the camera moved
inside it.

**4. The 256-column wrap test**, reported as inconclusive. The reason was the
test: with a 70% template the search range is ±74 px, so a 256 px wrap is
unreachable by construction. The conclusion drawn from it was not established.

### 18.7.1 Two bugs in an instrument written in this same session

§4.11.1's lesson arrived again, unchanged, in new code.

`tools/frame_gen/vram_trace.lua` produced **runs of length 1 for every write**,
twice, for different reasons — and both times it wrote a plausible file, so "it
ran" was not "it measured":

1. `flush()` on **every** `$2006` write, but the game writes `$2006` twice per
   address setup.
2. `pending.addr == vl`, always false because `vl` was already incremented past
   it at the end of the previous write. Continuity is `vl == pending.addr + pending.n`.

The second was carried over faithfully from the scratch script it was promoted
from. `MINN` filtered nothing in either case and said nothing about it.

`tools/world_camera.py` had three more before it was usable — SSD normalised by
overlap area (which makes a quarter-frame of flat sky beat the whole picture, so
every search ran to its boundary reporting "100% agreement"); a template cut from
the top-left (so leftward pans were unreachable by construction); and a missing
`cx0` (a per-step bias that reads as a 1,647-column world). Its self-test — **a
frame compared against itself must return exactly 0,0** — is the cheapest proof
the index arithmetic is right, and it is what would have caught all three.

### 18.8 An unexplored lead, recorded so it is not re-derived

The screen-load path was never traced *backwards* from the drawer to whatever
computes its block pointer, so the lookup is still unlocated. But research §7.5
already established the shape of the index, from the save file rather than the
renderer: **block 2's `$7DF0` holds the map/scene id, which the game keeps at
zero-page `$6C`, and "three ROM tables index a 64-entry table with it."** That is a
map id into a 64-entry table, and the drawer wants a pointer into a `[ptr, W, H]`
block. **The question worth asking first is whether one of those three 64-entry
tables is a block pointer table** — a 64-entry list of 16-bit pointers is 128 bytes
and would be trivially recognisable in a bank, and it would answer the question
without any of the bank arithmetic §18.2 warns about.

**MEASURED, 2026-10-22: THERE IS NO SUCH TABLE.** The PRG was scanned for
every block header — the format is self-describing and self-referential, so a
header is a strong test rather than a guess: a pointer that lands on a PRG
offset whose bytes are exactly `[W, H]`. **173 headers** were found (25 of them
32×32, 12 of 16×16, 9 of 32×6, and a long tail of UI strips), and then the whole
256 KB was scanned for a run of 16-bit little-endian values that are all **block
pointers**. The longest run of **distinct** block pointers is **3**.

So the three 64-entry tables that `$6C` indexes are **not** block pointer tables,
and the map's blocks cannot be found by lookup. The sequence is compiled into
the game's own screen builder, as a run of `LDA $xxxx / STA $8E` pairs — which
§21.8's 32 sites already were. **The lead is closed: there is no table, and the
route to the map ahead is to read the sequence out of the CODE.**

### 18.9 What this changes, and what it does not

**§4.9's verdict stands, now on a mechanism rather than a correlation**: 32
columns is a wiring ceiling (`ciram_index()` drops v bit 10 on reads *and*
writes), the nametable is one page drawn by a drawer whose stride is hard-coded
to 32, the source block is self-contained, and the second page is empty. A wide
canvas here can only be a wider frame around those same 256 columns. That was built
— the game's own 248×222 box centred with backdrop either side — and then
**deleted**, because it required a patch and its own manifest would have declined
every frame on this cartridge.

> **THIS VERDICT WAS WRONG, AND §19 UNDOES IT.** The drawer, the stride and the
> empty second page are all real, and all three are about the **nametable**. The
> nametable is a 32-column WINDOW, not the map: the game streams the map's columns
> into it as the camera moves, one column per tile of travel, so the map is wider
> than the screen and the wide canvas can show the part the game has already drawn
> past. Read §19 before acting on this section.

**Three errors in this repository's own documentation are corrected here**: §4.10's
`$C67D` listing (role and entry count), `AGENTS.md`'s disassembler offset formula,
and `AGENTS.md`'s claim that the sibling's world bounds come from map data. They
come from a **camera clamp in the sibling's own code**, verified byte-exact against
its ROM:

The sibling's clamp (listing omitted) zeroes its camera variable at `$E6AB`, then at `$E6AF`/`$E6B9` clamps it to [40, 224] (`CMP $61` / `BCC` / `BCS` against `$61`) before storing the camera pair — read from the game's own code, verified byte-exact there.

So `WORLD = [40, 224 + 256) = [40, 480)` — a statement about the game rather than
about the margin, and the only method in this family that has ever worked. **The
clamp instructions are at `$E6AF` and `$E6B9`, not at `$E6AB`**, which is the
routine's entry and holds something else entirely. (The sibling's own
`sdb_host_extras.c:209` comments cite `$A6AF`/`$A6B9` — the same `$A000`-vs-`$E000`
bank error §18.2 is about, in the other direction. Worth telling them.)

**The real debt this session exposed is §4.11.** `cyc_render_line_scroll_y()`
reports the row the PPU fetched **+3 coarse rows wrong on 144 of 192 playfield
lines** on this cart, per §4.11.1's corrected decode. `CRYS_TRACE`'s y column reads
through it and is therefore not evidence about vertical extent. **§18.7 is not a
consequence of that, though the two are easy to conflate**: those retractions came
from `world_camera.py`'s shift chain, which reads pictures and never touches the
accessor. What the accessor costs is the *easy* route to a vertical answer — the
walk's own measurements were picture-based and survived intact. The narrow
`capture_line()` fix is scoped in §4.11.1 and is plan item 6b.

---

## 19. The Retraction Undone: The Map Is Wider Than the Screen

Measured 2026-10-19. This section exists because §18 got it wrong, and because the
way it got it wrong is the fifth instance of one mistake.

### 19.1 What §18 claimed, and what was wrong with it

§18 concluded that the town is one nametable wide and that a wide canvas could
only ever be a wider frame around the same 256 columns. The evidence it used:

- the drawer advances the nametable by a hard-coded **32** columns per row;
- the second nametable page is uniformly tile `$00`;
- the game "repaints page 0 column by column **while the camera stands still**",
  and was therefore not streaming the map.

**The first two are true and are about the NAMETABLE. The third was measured on the
wrong run.** The second playthrough's camera does not move for most of its length,
so of course the game was not streaming anything — there was nothing to stream.
The retraction generalised "the game writes while the camera stands still" from a
run in which the camera stood still, and used it to remove the one piece of
evidence that the map was wider than the screen.

**A camera or scroll range is a statement about the window, never about the map.**
The camera was in the window here, not on the map. §18.7's own retractions were
the same mistake three more times.

### 19.2 The map is streamed, and the writes say so

The capture that settles it is a deliberate walk through the town
(`tmp/town_walk`, 3,864 frames, the player holding LEFT from 2494 to 2735). The
camera's range over it is **[-7, 257]** with a 256-pixel view, so the camera travels
264 pixels and the world it can reach is 520 pixels — **65 tiles**, against a
scroll that is 64 tiles wide. The camera genuinely cannot address all of it.

The game's own writes, diffed between consecutive frames:

```
f2865  nametable col  5      f2893 → col 28
f2869  nametable col  4      f2898 → col 27
f2873  nametable col  3      f2904 → col 26
f2877  nametable col  2      f2912 → col 24
f2881  nametable col  1      f2920 → col 22
f2885  nametable col  0      f2929 → col 20
f2889  nametable col 29      (wrap)
```

**One column every 4 frames, descending, wrapping.** The camera moves 2 px per
frame, so 4 frames is 8 px — **exactly one tile**. The game streams the map's
columns into the nametable at precisely the rate the camera advances, in the
direction of travel. The same pattern appears at frames 2428–2452 (cols 28, 29, 0,
1, 2, 3, 4) and 3218–3285 (16, 15, 14, …, 1).

§18.5 saw these writes and called them a periodic repaint, because the window it
looked at had a stationary camera.

### 19.3 The PPU reads the nametable's own 32 columns, and that is the whole trick

The PPU's coarse X is five bits plus the page bit, so the tile it fetches is
always one of the **nametable's own 32 columns**. The nametable is therefore a
WINDOW, not a wider map, and the wider world is the map the game has already
streamed PAST. A wide canvas can show it.

The camera is **not in RAM**: it was searched for as a byte, as a 16-bit
little-endian value, in tiles and in pixels, against four hypotheses, and found in
none of them. The game computes it.

### 19.4 The reconstruction is exact, and it needed the engine

**This is the record of the design that was REPLACED, and it is kept because the
engine patch it needed is still active.** The reconstruction it describes — the
playfield rebuilt from the frame's own nametable, CHR, palette and per-line
scroll, and compared with the machine's own background capture — is **not in the
tree any more**. The map model of §20 reads the machine's own pixels instead of
rebuilding them, and the diagnostic that made this comparison is now the seam
gate on the map strip (§20.9).

At the time, the reconstruction read:

```
crys: widescreen reconstruction vs the machine's own background: 188 of 61440 pixels differ
```

**0.31%**, and 184 and 197 on two more town frames — inside the sibling project's
2% gate. Most of the remainder is the PPU's eight-column left clip, the same eight
columns the overscan crop removes.

**The number is not reproducible from this tree, and the diagnostic that printed
it no longer measures anything.** `crys_ws_compositor()` returns 0 and paints
only the margins, so the line that reported it was printing a constant. The
diagnostic now reports the **gate's** verdict instead — the map strip against
the machine's own background at the camera's own position — which is a number
that can be wrong (§20.9).

Three things had to be right, and **none of them was a convention**:

1. **The frame, not the state.** The live accessors return the NEXT frame's
   nametable, palette and CHR at a frame boundary, because a game writes them in
   vblank. With the live ones, 34,513 of 61,440 pixels differed and **no**
   combination of the tile, attribute, pattern or page conventions fixed it — it was
   never a convention. `patches/001-frame-state-capture` is active and
   upstreamable, and its own header carries none of this project's history.
2. **The page bit is wrong for the status bar.** The MMC3 IRQ handler at `$F443`
   rewrites `$2006` mid-frame, zeroing v's high bits, so the bottom band is drawn
   from page 0 while the accessor reports page 1. The two are told apart by their
   mask, and the gate judges the map rows only. This is §4.11.1's "vertical
   nametable page disagrees on rows 168–238", confirmed.
3. **The tile's column is the world column**, `(wx >> 3) & 31`, not the native
   offset.

### 19.5 What is still open

**The margins.** The world is a 64-column cylinder — the scroll's own space — and
the game's placement of the map's columns in the nametable is **not** the scroll's:
filling the world by the scroll's base agrees with the nametable for **200 of 768
columns**, and the town's art is repetitive enough that matching by content cannot
tell the columns apart either. So the compositor has to learn the placement from
the streaming's ORDER, which is the one piece left.

Until it does, the margins are **backdrop rather than the wrong columns**, which
is the artefact the first widescreen attempt shipped and which no gate that checks
colour would ever have caught.

### 19.6 The retraction record

- **§18.5's "the game does not stream the map"** — undone. It was measured on a
  run whose camera did not move.
- **§18.9's "a wide canvas can only be a wider frame around the same 256
  columns"** — undone.
- **The archived patch** — revived the same day, and its archive note's own
  measurement ("at frame 2600 of a town route the map the boundary read was the
  cave entrance and its dialog box while the frame on screen was the town") was
  the evidence all along: a streamed map read one frame early.
- **`AGENTS.md`'s "a wide canvas therefore paints no map"** — undone.

---

## 20. The Margins — moved to [`widescreen.md`](widescreen.md)

§20 (strip-and-count margins), §21 (design history and engine contract),
§22 (the RCRness model), and §23 (the disassembly-based decode design as
shipped, with its verification record) now live in
[`docs/widescreen.md`](widescreen.md), with their section numbers intact.
They were split out because the widescreen record had grown to half of
this file. Citations of the form `research §23.8` land here first and
resolve there; no number was renumbered.

**The one-paragraph current state** (detail in `widescreen.md` §23):
a location is a grid of 256×240 screens; the host decodes it from ROM at
the absolute camera (`$3C–$3F` + `($3A,$3B)`, latched at `$07D8`) and
renders the margins from the build-time CHR cache with the frame palette,
clipped to the location rectangle (solid black outside). The centre stays
the machine's own picture. Frame log byte-identical, feature on or off.
