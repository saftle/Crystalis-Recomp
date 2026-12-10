# Crystalis Recomp — Research Notebook

> Status: the stock ROM builds, boots and runs on the cycle-accurate backend.
> Two full played sessions have been co-simulated against MesenCE and pass on
> the picture (§5, §6, §10); the byte state diverges progressively in both,
> every class understood and none of it visible. Two display mods ship (the
> overscan crop, §4, and widescreen, §23), both off by default. Every number
> below was measured on this machine on the date in its section, and the
> command that produced it is given with it.

Sections are numbered and **never renumbered** — a section that is superseded gets
struck through, and the rest keep their numbers, because `research §N` is a stable
handle cited from `AGENTS.md`, `README.md` and `plan.md`.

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
   horizontal page bit on reads *and* writes, and the game's own screen builder at
   `$81F0` has a **hard-coded destination stride of 32**. **All of that is about
   the NAMETABLE, and none of it is about the map.** §18 read it as being about
   the map — from a played walk through the entire town — and was wrong; §19
   undid it by looking at the game's own writes. An overscan **crop** is
   therefore one of the two display features that ship:
   `crystalis.overscan-crop` presents the game's own 248×222 rectangle, derived
   from the box the game draws inside (§4.4). **The rule that catches the wrong
   answers: a camera or scroll range is a statement about the window, never
   about the map** — §4.8 mistakes 2 and 3, §4.10's `$C67D`, and §18's own
   "the game does not stream the map", which was measured on a run whose camera
   stood still.
4. **A wide canvas IS possible, and §3 above is wrong about that** (§19, §20;
   **superseded in mechanism by §23** — the shipped feature decodes the whole
   location from ROM at the absolute camera instead of copying the machine's
   pixels at a counted position; the §19/§20 measurements below remain true
   about the game, but the strip/count model they built is gone).
   The map is **wider than the screen** and the game **streams** it through the
   nametable as the camera walks (§19.2). The picture in front of the camera is
   a window onto a **stationary map**, so a wider frame can show more of that map
   beside the character — with the margin's art being the **machine's own
   pixels**, copied out of the frame as the camera passes over them (§20.1). The
   camera's map position is **counted**, never read: the scroll's nine bits name
   a cylinder, and reading it put the town's house on the far side of the canvas,
   **mirrored**, where the border wall should have been (§20.1). The crop cuts a
   hole in the **middle** of the canvas, so the west margin must supply the
   native's eight fill columns back (§20.2). And the map's **art animates** —
   18.1% of the playfield's background pixels change over 40 frames with the
   camera completely stationary — which is why two frames' art never matches
   completely (§20.3). The margin's extent is **the map's**, not a constant: the
   map's art is contiguous from the picture's edge to wherever the game has drawn
   it, and the canvas simply runs out earlier at the narrower aspects (§20.5).
   Ships as `crystalis.widescreen`, **off by default** (§20.7).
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
from the retail dump — though it never says. Its `.byte` blocks carry explicit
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

## 20. The Margins: The Map's Own Pixels, Counted

§19.5 left one piece: the game's placement of the map's columns in the nametable
is not the scroll's, so the margin had to learn the placement from the
streaming's ORDER. It does not have to. There is a simpler model, and it is
measured here.

### 20.1 The map does not move; the picture slides over it

The picture in front of the camera is a **window onto a stationary map**. The
camera's map position is therefore a single number, and the picture's column
`j` shows the map's pixel `map_x + j`. The margin is that same map, at the
columns beside the window.

The camera's position is **COUNTED**, not read. The scroll's own nine bits name
a cylinder — the map is 65 tiles and the scroll is 64 — so a column 33 tiles east
of the camera is the same number as one 31 tiles west. Reading the scroll put
the town's house on the far side of the canvas, **mirrored**, where the border
wall should have been. Counting the scroll's *changes* never aliases.

### 20.2 The crop cuts a hole in the MIDDLE of the canvas

The canvas is one continuous map, and the crop removes the native picture's own
**eight left fill columns** from the **middle** of it — the PPU's left-column
fill, which the background pipeline cannot output a pixel for. The presented
image is therefore

```
[west margin 135][native columns 8..255 = 248][east margin 135] = 518
```

and the **west margin has to supply those eight columns back**, or the map has
an eight-column hole at the seam. The margin's columns are:

| | map column |
|---|---|
| west margin, presented column `p` (0..134) | `map_x + p - 127` |
| native column `j` (8..255) | `map_x + j` |
| east margin, presented column `q` (0..134) | `map_x + 256 + q` |

One continuous run of 518 map columns, no hole and no repeat. The west margin's
last column is `map_x + 7` — the column immediately west of native column 8 —
and the east margin's first is `map_x + 256`, the column immediately east of
native column 255.

### 20.3 The map's art changes over time, and the town animates

The map's columns stay where they are, but the map's art is **not frozen**.
Measured with the camera completely stationary in the town, over 40 frames:

> **9,938 of 47,616 playfield background pixels changed — 18.1%.**

The water flows and the torches burn. Two things follow, and both were mistaken
for bugs before they were measured:

- a cell written twice with different art is the **game's animation**, not a
  miscounted position, so the strip is written every frame and the latest
  sighting wins;
- a comparison of two frames' art never matches **completely**. The margin's
  columns match the frame that drew them on ~98% of rows.

The position counting is checked by the **gate** instead, which compares the
strip against the picture at the camera's own position every frame: a miscount
would put the wrong art there and the gate would refuse the margin.

### 20.4 What the margin's art is, and where it comes from

The east margin's 135 columns at frame 2920 are the native block's columns
**104..238** at frame 2760 — and `256 - move` is exactly what the map's
arithmetic names, with `move` the camera's travel between the two frames. The
counted camera position is **1024** at frame 2760 and **872** at frame 2920, so it
moved **152** west, and the margin's first column is the map column
`872 + 256 = 1128`, which is the block's column `1128 - 1024 = 104`.

**The 8 is the crop's, and it is where the arithmetic gets confusing.** The
block the comparison uses is the **presented** one, which starts at the native's
column 8 because the crop took the native picture's own eight left fill columns
out of it. So the presented block's column `k` is the map column
`map_x + k + 8`, and the margin's first column lands on the presented block's
column `1128 - 1024 - 8 = 96` — which is the native's column 104. **Measured:**
the best matching offset is **96** of the presented block, at 729 of 25,920
pixels differing (2.81%), while the neighbours of a tile either side are at 34%
and 50%. The art is repetitive, so several offsets score similarly, and the
prediction is the one that wins.

The predicted offset beats **every other offset** at 20 of 21 candidate frames.

The west margin is tested differently, because each of its columns was drawn at a
**different** frame: the camera walking back east overwrites the column it
passes, one column at a time. Each column matches the frame that drew it, at the
native column the arithmetic names, on 5 of 6 testable columns (the sixth
is a column the camera drew mid-turn).

The gate passes on **3,898 of 3,900** frames of the town capture. The two it
declines are the boot fade at frame 6 — where the world is stale and declining is
right — and frame 3237.

### 20.5 The margin's extent is the map's, and it is contiguous

**The map's art is one run, and the canvas is a window onto it.** At frame 2920
the camera has walked **east**, and at frame 3200 it has walked back **west**,
and the map's art follows it in both cases:

| | presented | the picture | the map's art | west of the picture | east |
|---|---|---|---|---|---|
| **frame 2920** | | | | | |
| 16:9 | 394 | 73..320 | 73..393 | 0 | **73** (the whole margin) |
| 21:9 | 518 | 135..382 | 135..517 | 0 | **135** (the whole margin) |
| 32:9 | 790 | 271..518 | 271..670 | 0 | **152** |
| **frame 3200** | | | | | |
| 16:9 | 394 | 73..320 | 0..320 | **73** (the whole margin) | 0 |
| 21:9 | 518 | 135..382 | 0..382 | **135** (the whole margin) | 0 |
| 32:9 | 790 | 271..518 | 117..518 | **154** | 0 |

**Read the 32:9 rows against the 16:9 ones and the model is visible.** At frame
2920 the 16:9 canvas shows map columns `map_x+8 .. map_x+328`, the 21:9 shows
`map_x+8 .. map_x+390` and the 32:9 shows `map_x+8 .. map_x+407` — **the same
run of map, cut off by the canvas**. The art reaches the canvas's edge at the
narrow aspects and stops at the map's own edge at the wide one. That is the whole
claim: **the margin's extent is the map's, and the canvas is a window onto it**,
so a wider canvas shows more of the same map rather than a different thing.

At frame 3200 the run is the other way round: the camera walked back west, so the
art runs from the map's western edge to the picture's eastern edge, and the east
margin is empty because the game has not drawn anything east of where the camera
has been.

**The measurement that produced this table is `tools/ws_frames.py`, and its
backdrop reference is the thing to read before trusting it.** The backdrop is the
game's palette entry 0, and the compositor fills the margin's status-bar band
with it — so **the bottom-left pixel of the presented frame is always the
backdrop**. The obvious reference, the pixel at (2, 2), is in the **west margin**,
and the moment the margin has any art in it that pixel becomes an art colour and
every backdrop column in the east margin reads as art. An earlier version of this
table was measured that way, and it reported 82 columns of art in an east margin
that holds none.

### 20.6 The reported artefact is gone

The user captured frame 2601 of the town with the old build and reported the
right margin showing a mirrored copy of the house where the border wall should
be. Against that capture:

| | east margin columns carrying art |
|---|---|
| the user's capture | **128 of 135** — a mirrored duplicate of the house |
| the build as it now stands | **0 of 135** — blank, as asked |

The west margin goes from **1 of 135** to **0 of 135**, and the native block is
identical to the user's capture on 47,105 of 47,120 pixels; the remainder is the
town's own animation over the one frame of difference.

**The backdrop reference for that count is the same one §20.5 names** — the
bottom-left pixel of the presented frame, which is in the margin's status-bar
band and is therefore always the game's palette entry 0. Read from (2, 2) it
would be the west margin's art colour on any frame where the west margin has
art, and every backdrop column in the east margin would count as art.

### 20.6.1 Where the map is, and what it would take to show the part you have not walked

**The map is not in RAM, and the camera is not either.** Measured from the
engine's own `--mem-out` dump, in the town:

| | |
|---|---|
| the 8 KB battery RAM, live bytes | **1,625**, in runs of 123, 137, 45, 32, 128, 80, 81, 18, 9… — the HUD's 256-byte tile window at `$6000`, the attributes, the palettes, the descriptors, the flags, the inventories, and the three save blocks |
| **the longest run in it** | **under 512 bytes** — and a 32×30 tile map would need **1,024** |
| the camera | not in RAM: it was searched for as a byte, as a 16-bit little-endian value, in tiles and in pixels, against four hypotheses, and found in none of them (§19.3). **The game computes it.** |

**So the map is in ROM**, in the game's own self-describing blocks — 173 of them
(§18.8). The town's is at PRG `0x259D0`: `D2 99 20 20`, a pointer to its own
width byte, W = H = `$20`, and 1,024 bytes of tile data behind it, with the
next block's header immediately after at `0x25DD4`.

**WHICH MEANS THE PART YOU HAVE NOT WALKED IS ALREADY THERE, AND THE WORK IS
KNOWN.** Three steps, in order:

1. **Find the chunk east of the camera.** The map's chunks are listed in the
   game's own screen builder as a sequence of `LDA $xxxx / STA $8E` pairs, so
   the sequence can be **parsed out of the ROM**. There is no table to look it up
   in (§18.8) and there does not need to be: the sequence is right there.
2. **Put the chunk's tiles in the nametable.** The engine's mod API does this
   exactly, and exactly this way: `cyc_mod_isolate_begin()` makes the machine a
   scratch copy, `cyc_mod_poke()` writes the drawer's source pointer `$8E/$8F`
   "exactly as a CPU store would change them", and `cyc_mod_call()` JSRs to the
   game's **own drawer** with it. No clock runs, and the machine is restored
   bit-for-bit afterwards, so the guest never sees it.
3. **Turn those tiles into pixels.** An isolated call runs **no PPU dots**, so it
   cannot produce pixels itself — the nametable holds tiles. This is the
   reconstruction, and §19.4 measured it as **exact to 0.31%** with the
   frame-state patch that is already active.

**AND HERE IS THE THING WORTH SAYING OUT LOUD: step 3 is the only thing
standing between the feature and the whole map, and the rule that forbids it
(§21.9) was written for a different danger.** The renderer of §20.6.4 is that
step 3, and it works. The world cache was wrong because
it **anchored a world coordinate on the camera** (§21.13) — the camera wraps, so
one column was cached at two world positions. A re-render of the game's **own**
nametable, with the frame's **own** CHR and palette, has no camera in it at all.
**The two are not the same risk, and the rule that forbids the second was written
about the first.**

### 20.6.2 How the map's columns actually reach the nametable — and §18.2 was wrong

**§18.2 says the `$C67D` blitter "never draws the map", and that is WRONG.** It
measured the blitter over a 14,434-frame playthrough and found it firing on six
frames' worth of water and torch animation — **on a run whose camera does not
move for most of its length**. On a run where the camera *is* walking, the
blitter is the thing that streams the map.

**MEASURED, live, from the engine's own cycle trace** (`--trace-frame` gives the
PC and every bus access). The game's own writes put **one column into the
nametable every four frames, descending** — 31, 30, 29, 28 … — which is §19.2's
pattern, and the trace shows those writes come from the `$C67D` blitter and not
from the rectangle drawer at `$81F0`.

**AND THE DESCRIPTOR, READ LIVE, IS THE MAP'S COLUMN:**

The live descriptor the trace read at `$C67D` (listing omitted): it walks the 8 entries at `$6200`, loads the address high/low bytes to `$2006`, the length to `$0D`, the source index to Y, and copies `$6000,Y` to `$2007`.

At frame 2382 the live descriptor was: **the destination's low byte `$1F`, the
length `$1E` = 30, the source offset `$20` = 32.** So: **30 tiles, out of the
`$6000` window, into one nametable column** — and the length 30 is the map's
**30 rows**. The map is 30 rows tall and the column is the map's full height.

**AND THE WINDOW IS REFILLED FROM THE ROM.** The refill is at `$86FD`:

The refill loop at `$86FD` (listing omitted) copies 144 bytes from the ROM table at `$A77C` into the `$6000` window (and 24 attribute bytes from `$6078` to `$6100`).

**144 bytes copied from `$A77C` — a table in the ROM — into the `$6000` window**,
and 24 bytes of attributes duplicated from `$6078` to `$6100`. The copy loop
appears **once** in the whole 256 KB PRG, at 4 KB bank `$1E`, and `$A77C` is in
the *same* switchable slot — so **the map's data is in the ROM and the game's
PRG banking selects which chunk is live.**

**SO THE MAP AHEAD IS REACHABLE, and the missing piece is narrow:** which chunk
the map's column N belongs to. The map's chunks are in the ROM; the game picks
one by switching the bank; and `$C67D`'s descriptor says which 30 bytes of the
window go where.

### 20.6.3 A second bug in the feature's own count, found on the way

The renderer needs the map's row origin, and the feature's count is supposed to
be it. **They disagreed.** Measured: the count and the accessor agreed on the
map's row origin on only **693 of 3,200 frames**, and they differed by a
constant that changed at each screen change — 236, 192, 200, 8, 3.

The reason is that the count follows the scroll's **changes**, and a screen change
moves the scroll by more than the count can follow: `crys_ws_delta()` takes the
smaller way round, so the count ends up somewhere else. **The fix is to
re-anchor the count to the scroll when the world is cleared** — a screen change
empties the strip, so there is nothing for the count to be inconsistent with.
After it: **3,200 of 3,200 frames agree**, and the margin's output is **unchanged**
(the west margin's 8×8 blocks carrying art is identical on every frame checked).

That is a real correctness fix to the feature and it costs nothing: the strip's
contents and indices were already consistent with each other, and now they are
consistent with the *game's* scroll as well, which is what lets the renderer and
the strip share one vertical origin.

**AND THE RENDERER-FED STRIP, WHICH IS NOT SHIPPED.** Filling the strip from the
reconstruction instead of from the machine's picture would give the margin the
map's **full height** — the nametable holds all 30 rows and the picture shows
only 24 — and **measured, it does**: the west margin's 8×8 blocks carrying art
go from **67–74% to 82–94%**, and the rows it adds are the map's, not
invention.

**It is not shipped, because it was not PROVEN to put the right pixels there.**
Two attempts were made to confirm it and one of them put visible wrong art in
the margin — the "blue stripes" — and the cause was a **one-row** mistake in the
renderer: the map's continuation past the playfield was started from line 191,
**which is already the status bar's line on a town frame**, so the map's bottom
48 rows were continued from the HUD's scroll. That was found and fixed, and the
remaining question — whether the renderer's output is the map's art at the map's
position, pixel for pixel, over a whole capture — is **not yet answered**.

**So the rule this project holds itself to is the one that decides it: a margin
showing real map art in the wrong place is worse than a margin showing nothing,
and a diagnostic that cannot fail is not a diagnostic.** The renderer is kept,
measured, and scored by a diagnostic that can fail; the FILL stays on the
machine's own pixels until the renderer's output is shown to be the map's art at
the map's position, over a whole capture, with a gate that would catch it if it
were not.

### 20.6.4 The renderer, built and measured

**`src/crys_recon.c` exists and it works.** It rebuilds the playfield from the
frame's own nametable, CHR and palette and is scored against the machine's own
background capture, pixel for pixel:

| | |
|---|---|
| the town walk, 3,200 frames, columns 8..255 | **2.48%** of the pixels differ |
| the boot and the title, 1,100 frames | **1.37%** |
| the difference map, frame 2601 | **the top 176 rows are EXACT**; the error is confined to the band below the game's mid-frame scroll split |

**Three things had to be right, and only two of them were obvious.**

1. **The attributes are at `$23C0`, not `$2400`.** The attribute table is the last
   64 bytes of the 1 KB nametable page, and **on this cartridge `$2400` is the
   SAME PAGE as `$2000`** (§4.6). Reading them from `$2400` reads the nametable's
   first bytes, every tile is given the wrong palette, and **36.83%** of the
   picture differs. It is the same mistake as everywhere else in this project: a
   fact about the *window* read as a fact about the *map*.
2. **Each line's own scroll, not line 0's.** The game splits the scroll
   mid-frame, so a screen is a stack of bands with different scrolls, and one
   scroll for the whole picture is right only for the band line 0 is in.
3. **The vertical accessor is wrong by a constant in the band below the split**,
   which is §4.11.1's "+3 coarse rows" — and it is **calibratable at runtime**,
   because the machine's own background capture is the truth for the band above
   the split, and the bands are discoverable from the scroll's discontinuities.

**AND THE ANSWER TO "does this replace the strip or add to it" IS: IT ADDS, AND
THE WAY IT ADDS IS THE INTERESTING PART.**

| what the margin shows | where it comes from | today |
|---|---|---|
| the camera's own columns | **the machine's own picture** — exact, and already there | ✓ already used |
| the map's rows the camera is **not** showing | **the renderer** — the nametable has all 30 rows | ✗ the strip only learns the 24 the camera shows |
| the columns the camera has **passed** | the strip | ✓ |
| the columns **ahead** | the renderer, on a chunk the game is asked to draw | ✗ |

**So the renderer alone, with no isolated call and no chunk sequence, fixes two
of the three defects the feature has.** The margin's **holes** go, because the
map's rows come from the nametable instead of from what the camera happened to
sweep; and the margin's **staleness** goes, because the map is re-rendered
**fresh** every frame instead of being a memory of the camera's last visit.
**The isolated call and the chunk sequence are what reach the map AHEAD, and
they are a separate, larger piece of work.**

**AND THE PREMISE CHECKS OUT, which was worth measuring: the map does NOT wrap.**
At frame 2920 the east margin's 135 columns are **0 of 135** identical to the
picture's own columns, so the margin is showing genuine map columns and not the
picture's left edge coming round. That is §19's claim, and it is the one the
whole feature rests on.

### 20.7 What ships, and what is still open

**Ships**: `crystalis.widescreen`, presenting 16:9 / 21:9 / 32:9, **off by
default**. The centre of a wide frame is the machine's own picture, copied
verbatim; the guest is never touched. The widths are computed from the
**cropped** 222 rows and not from 240 — the engine's own 240-row figures
(426 / 560 / 854) would silently ship 34:9 against a cropped picture.

**Still open**:

* **The map ahead is black**, because the game has not drawn it. That is the
  cartridge's limit, not the mod's: the game streams the map in as the camera
  walks, and the map the game has not drawn is **in ROM**, in the game's own
  blocks. **§20.6.1 has the route and the three steps** — the chunk sequence is
  in the code, the engine can ask the game to draw a chunk in isolation, and the
  pixels need a re-render that §19.4 measured as exact. It is a separate piece
  of work, and the one decision it needs is whether to lift §21.9's ban on
  re-rendering, which that rule was written about the camera-anchored world
  cache and not about this.
* **The vertical origin is not tracked.** The map's rows are indexed by the
  camera's counted vertical position, which is **wrapped into the map's 240-px
  vertical cylinder** (§20.8) so it cannot walk off the strip, and whose
  *movement* is the raw scroll delta taken modulo that cylinder, so the page
  bit's pollution cannot throw it out by 240 rows. What is still not learned is
  the map's *origin* in the vertical — which screen the game last drew — and the
  practical effect is the same as the horizontal: the world is emptied when the
  game draws a new screen.
* The feature is **off by default** until the above is settled.

### 20.8 A vertical camera move, and the page bit under the playfield's feet

**Found from a windowed capture, and it took two reports to get right.** The
symptom: **moving vertically made the margin vanish**, and the map had to be
walked horizontally to come back. In the first capture that reported it, the
town's margin at frame 3101 was full of the map and at frame 3111 — ten frames
later, after the player had walked UP — it was **backdrop on both sides**, with
the picture alone in the middle.

**There were two causes, and fixing the first one made the symptom worse.**

**THE FIRST: A VERTICAL PAN LOOKS LIKE A NEW SCREEN.** The world is cleared when
the game draws a different screen, and the test for that was "the camera did not
move and more than 200 columns changed". A vertical pan moves **the whole
picture**, so every column changed, and the camera's *horizontal* movement was
the only movement the test looked at — a vertical pan moves no columns
horizontally, so `moved == 0` and the test fired. **Every vertical camera move
threw the map away.**

The fix is to shift the comparison vertically as well, by the camera's vertical
movement, and to require that the camera did not move **at all**:

```
before:  moved == 0                  && changed > 200  -> clear
after:   moved == 0 && vmoved == 0   && changed > 200  -> clear
```

**And that fix is not enough — it is what the SECOND capture caught.** With the
world no longer thrown away, the margin came back, and it came back **wrong**:
the map's art in the margins sat at a different height from the art in the
picture, so there was a **seam** across the canvas at the margin's edge, and
walking horizontally replaced the art with the right art a piece at a time. A
blank margin is obviously wrong; **a misaligned margin is the one failure this
feature must never have**, and the first fix turned the first into the second.

**THE SECOND, AND THE ACTUAL CAUSE: THE ACCESSOR'S VERTICAL VALUE IS POLLUTED
BY THE PAGE BIT.** The counted vertical position is the scroll's change from one
frame to the next, and the scroll's value is read with
`cyc_render_line_scroll_y()`, which is

```
((v >> 11) & 1) * 240 + ((v >> 5) & 31) * 8 + ((v >> 12) & 7)
```

**The page bit is `v` bit 11, and it belongs to the STATUS BAR's address** — the
MMC3 IRQ handler rewrites `$2006` mid-frame, and the page bit moves with it.
So the accessor's value is the playfield's scroll **plus a multiple of 240**,
and it JUMPS by 240 (or 242, or 478) while the camera moved two pixels.

**MEASURED, on the capture that reported it.** At frame 2721 the raw delta was
**-242** where the camera moved **-2** — and `-242 mod 240` is `-2`. The count
took the raw difference, so from that frame on it was **240 rows out**, forever.
The count then wrapped at 480, which put it back by luck, and then it was out
again: the margin's art was the right map at the right column and the **wrong
row**.

**The fix is that 240 is not a guess.** The PPU's coarse Y wraps at **30 rows**
and toggles the page bit, so the map's vertical world is a cylinder of **30
rows = 240 pixels**, and the page bit is exactly a multiple of it. So:

* the **movement** is the raw delta taken **modulo 240**, signed into
  [-120, +120);
* the **count** is wrapped into the same 240;
* the **strip's rows** are indexed modulo it, and the strip is 240 rows tall
  rather than 480 — which also halves its memory.

**WHAT IT COST AND WHAT IT BOUGHT:**

| | the first fix | after the page bit |
|---|---|---|
| the world was cleared (5,451-frame capture) | 27 → 16 | **16** |
| the gate declined | 691 → 116 | **111** |
| the counted vertical position's range | −486..231 | **0..239** |
| the margin's art at the predicted map column **and row** | — | **matches, on every frame sampled** |

**The 16 clears that remain are genuine screen changes** — the boot fade, a START
press, the town's entry, a fade into the desert screen — and each was checked by
looking at the frames.

**AND A HYPOTHESIS THAT WAS MEASURED AND FALSIFIED.** The scroll is written in
vblank, so a frame is drawn with the scroll the frame *before* it set — which
makes it very plausible that the picture moves a frame behind the register, and
that the comparison should use the previous frame's delta. **Measured: that is
worse.** 25 clears against 16, and the reported frames go back to losing the
margin. **The register and the picture move together here.**

**The lesson, and it is the one worth keeping.** The first fix was correct and
it was **not enough**, and the only reason the second half was found is that
**the symptom changed shape and was reported again** — a blank margin became a
misaligned one, and a reader who had been told "fixed" looked again. **A fix
that changes a symptom is not a fix that has been checked.** The measure that
settled the second half was not the picture but the **accessor's own value
against the picture's movement**, frame by frame, over the whole capture.

### 20.8.1 What is left, and it is a limit rather than a bug

**A third report, from the same capture, and this one is a property of the
design rather than an error in it.** With both fixes in, the margin no longer
flashes off on a vertical move — the west margin at frame 2721 goes from
**empty** to **full of the town** — and the position is right: the margin's
columns match the machine's own picture at the correct map column **and** the
correct map row (exactly, on 71% of the rows; the rest is the town's own
animation), and the counted horizontal movement agrees with the picture's on all
but 12 of 300 sampled frames, those being the ±1 fine-scroll.

**But the margin is a MEMORY, and the town moves on without it.** Measured on
the frame at 2811, the margin's art came from **frames 2228 to 2332** — five
hundred frames earlier — because the camera has not been over those columns
since. And the town's water flows and its torches burn, so what the margin
shows is the map **as it was**, frozen, while the picture beside it shows the
map **as it is**. That is the "stale", and it is why the margin does not match
the picture.

**And the margin is never more than about half full**, because the machine
only ever shows a 24-row band of a 30-row map, so the feature learns a column's
rows only as the camera sweeps them. A vertical move puts the margin onto map
rows that were never swept at those columns: blank, and back again when the
camera returns. That is the "flashing off" that remains.

**THE MEASURE THAT SETTLED ALL OF IT, AND IT IS NOT THE HEADLESS ONE.** A
headless replay of the capture's vector is a **different run** — the native
blocks differ on 35% of the pixels at frame 2721 — so every measurement taken
headlessly is of a different game. A **windowed** replay of the same vector
(the capture script's `CRYS_VECTOR` mode) is **bit-identical** to the capture:
0 of 55,056 pixels differ at every frame checked. **Every question about a
capture has to be asked of the windowed replay**, and the headless one answers
a different question.

**WHAT WOULD ACTUALLY FIX IT, and it is a design decision rather than a bug
fix.** The margin is stale because the feature only learns the 24 rows the
camera is showing, and the machine's own nametable — which the game rewrites
as it streams each new column in, **all 32 rows of it** — holds the full
height. Learning the full height means re-rendering the nametable's tiles into
pixels, which is the reconstruction §21.9 rules out, and even then the
nametable only holds the **current** 32 columns, so the older ones would still
be as old as the camera's last visit. The alternative is to stop claiming the
margin shows the map, and to present it for what it is: the map the camera has
already walked over.

### 20.9 The map's lines, the gate, and two instruments that measured the wrong thing

**THE SCREEN IS A STACK OF BANDS, NOT ONE SCROLL.** The game splits the frame's
scroll mid-frame (§4.7, §9), so a screen is several bands, each with its own
scroll, and the bottom band is the status bar, pinned at world x 0 by the MMC3
IRQ handler. On a town frame the bands are rows 0..191 in two or three pieces
plus the status bar at 192..239:

```
f2600  y   0.. 24  sx=257  sy=215..239     <- the town's top band
       y  25..113  sx=  1  sy=  0.. 88     <- a DIFFERENT scroll
       y 114..190  sx=257  sy= 89..165
       y 191..239  sx=  0  sy=435..479     <- the status bar
```

**A band with a different scroll X is showing a different part of the world**,
and putting it into the strip at the camera's columns would put real pixels in
the wrong place — the one thing this feature must never do. So the map's lines
are the bands that share the camera's scroll, and the status bar is excluded by
its fixed place on this cartridge (its box's outer edge ends at y=225 and the
crop takes the 14 rows below it).

**THE VERTICAL ACCESSOR IS NOT USED FOR THAT, AND MUST NOT BE.** §4.11.1 measures
`cyc_render_line_scroll_y()` as **three coarse rows wrong on 144 of the 192
playfield lines** — an error that varies by line, so no constant offset fits it.
A map-line test built on it accepted **25 of the 192** playfield rows on 38 of 50
sampled frames, because a band that starts a fresh vertical scroll is not
"continuous" with line 0. **The horizontal accessor is sound**, and the test now
uses it alone.

**What it cost and what it bought, measured over the 3,900-frame town walk:**

| | before | after |
|---|---|---|
| cells the gate compared | 961,188 | **1,938,212** |
| disagreements | 463 (0.048%) | 1,259 (0.065%) |
| frames the gate declined | 1 | 2 (the extra one is the boot fade, where declining is right) |
| the margin's art, every presented frame | — | **unchanged** |

So the change is **behaviourally identical on the picture** and **doubles the
gate's coverage**: the same position counting is now checked against twice as
many of the strip's own cells. The vertical accessor is still read, but only for
the frame-to-frame **difference** the camera's movement is counted from, and a
constant per-line error cancels in a difference.

**AND TWO INSTRUMENTS WERE MEASURING THE WRONG THING.** Both are committed, and
both produced numbers that looked like measurements:

* **The presented picture's geometry.** The tools took the native block to be
  256 columns wide at `(width - 256) // 2 + 8`. **It is 248 columns wide**, at
  `(width - 248) // 2`, because the crop takes the native picture's own eight
  left fill columns out of the **middle** of a wide canvas. The old figure was
  four columns too far right, which cut the margin short — and a margin four
  columns short looks like a margin with a gap in it, which is not a thing this
  feature can have. `tools/ws_strip.py` was worse: it was **a whole tile** out.
* **The backdrop reference.** See §20.5. Both `tools/ws_frames.py` and
  `tools/ws_margins.py` took the pixel at (2, 2) as the backdrop, and that pixel
  is in the **west margin**. The moment the margin had art in it, the reference
  became an art colour and every backdrop column in the east margin counted as
  art — which is how §20.5's earlier table reported 82 columns of art in an east
  margin that holds none.

**AND A COMPARISON WITH NOTHING TO COMPARE IS NOT A PASS.** The gate used to
treat "no cells to compare" as agreement, because there is nothing to disagree
with. That is the wrong reading: **if the camera's own position holds no known
cells, the strip says nothing about it, and the margin would then be painted
from cells the camera is NOT over** — real map art, in the wrong place, which
is the one failure this feature must never have.

The gate now **declines** when there is nothing to compare. Over the town walk
that is 357 of 3,900 frames — the frames right after the world was cleared, and
the boot — and it costs **nothing**: the margin's art is **identical on all 195
presented frames** before and after the change, because on those frames the
strip had been cleared and the margin had nothing to show anyway. The gate's own
numbers do not move: 1,938,212 cells compared and 1,259 disagreements (0.065%).

**The two changes are separate and both were needed.** The map-line fix is what
doubles the gate's coverage; the gate's own strictness is what stops it
passing vacuously. Neither substitutes for the other: a wider gate that can pass
on nothing is worse than a narrow one that cannot.

**The lesson, which is the same one twice: an instrument's reference has to be
checked against the thing it is meant to reference.** The geometry was four
columns out and the backdrop was a pixel in the wrong place, and both produced a
table that read as a measurement. And a gate has to be asked what it does when
it has nothing to say.

## 21. The Widescreen Feature's Design History and Its Engine Contract

The margins are built (§20). This section is the rest of the record: the design
the feature was **first** built on, the measurements that killed it, the engine
capabilities the feature depends on, and the constraints any implementation of
it must honour. It is written as a record of what was tried and measured, not
as instructions.

### 21.1 The design that was built first, and what it was for

The first widescreen design was **not** "more of the map". It was "**the screen
next door**": the game is a series of screens, and when the player walks off the
east edge of one, the game draws a *different* screen. So a widescreen margin
could show the room the player is about to walk into, captured by the machine
itself on an earlier visit.

The design had five parts:

| | |
|---|---|
| **Identity** | A **tolerant match** of the native 256×240 picture against cached screens. Matched at **13.5%** at the time, and the number is not load-bearing (§21.4). |
| **Content** | The picture, snapshotted when a screen change is detected. |
| **Adjacency** | On a screen change, record `edge(from, direction, to)` **in both directions**. One traversal teaches both halves of an edge. |
| **Neighbour** | `neighbour = edge(current_screen, held_direction)`. An unknown edge ⇒ backdrop. |
| **Render** | Copy `native` into the centre. Blit the neighbour's cached picture into the margin, minus the status bar band. |

The engine patch `001-frame-state-capture` was required for it, and it is active
(`patches/active-patches.md`; §21.7 says what it provides).

### 21.2 Why the neighbour-screen design was abandoned

**It was superseded by the map model, and the reason is worth recording
because it was the same mistake twice.** The neighbour-screen design assumed
the town's camera pans *within one screen* and that crossing an edge is a cut.
Research §18 walked the whole town and found the opposite: **the map is wider
than one screen and the game streams it through the nametable as the camera
walks** (§19). So:

- the town has **no adjacent screen at all** — its camera pans inside one screen
  and wraps, and research §18.6 found no discontinuity in 970 frames of a
  deliberate walk. **A map that pans within a single screen is exactly the case
  where there is no neighbour to show**;
- the feature's home is the areas that **cut** — dungeons, caves, the overworld —
  and the map that pans is the one screen where the neighbour design had nothing
  to say;
- and the *map* model (§19, §20) shows the map itself, which is the thing the
  feature is named for.

### 21.3 Cut detection — measured, and it needed three corrections

**The test: a screen cut is a frame that no translation of the previous frame
explains.** A camera pan is a pure translation of the nametable, so frame N is
frame N−1 moved by the camera delta; a cut replaces the content, so nothing in
the search box fits it. Search **±4 px on both axes** (the town pans in both,
and a horizontal-only test makes every vertical pan look like a cut), then take
the best residual.

| | value | job |
|---|---|---|
| coarse skip | **8%** raw delta | skip the 81-shift search on frames already calm. Pure optimisation |
| **cut threshold** | **15% residual** after the best shift | **this is the test** |

**The threshold is measured, not chosen.** The residual of every frame that
cleared the coarse skip falls into two populations with an **empty band between
them**:

```
  8% .. 10%    807  <- pans
 10% .. 12%     95  <- pans
 12% .. 14%      4  <- the pan tail
 14% .. 16%      0  <- EMPTY
 16% .. 18%      7  <- cuts
 22% .. 30%     51  <- cuts
 30% .. 101%   177  <- cuts
```

**906 frames below it, 239 above it.**

**Scored against ground truth, not just reported** — a detector never checked
against a known positive is not a measurement:

```
scored against the town dump (12 known cuts, 270 known pan frames):
  known cuts found     12/12   missed: []
  known pans fired on  0/270   CLEAN
```

**IT WAS VALIDATED LIVE, IN A BUILD THAT NO LONGER EXISTS.** A C version of the
same test ran in the real host over the real playthrough, and found **239 cuts,
every one of them the same frame the offline tool found** — the two sets
identical apart from a **uniform +1 frame-numbering offset**, with **zero
unmatched on either side**. Two languages, one test, every frame of a
14,434-frame playthrough.

**That C detector was removed when the design was replaced**, and so was the
`CRYS_WS_MAP` diagnostic that reported it. **The cut detector is not in the tree
any more**, and nothing in the shipped feature needs it: the map model does not
look for screen changes at all, it looks at where the camera has been. This
section is the record of the design that was abandoned, and its measurements are
kept because they are how the design was killed.

**The cost was 1.02 ms per frame** — 14.7 s over 14,434 frames against a
131.6 s baseline. **6% of a 60 fps budget**, paid only while the feature was on.

#### 21.3.1 Three corrections, each of which was a bug in the feature

The cut test alone is not enough, and each of these was found by looking at a
picture rather than by reasoning.

**1. A FADE IS NOT A SCREEN.** Thirty of the 239 cuts have a picture with
**three or fewer distinct colours** — the boot fade, the town entry, the death
and restart wipes. A flat picture carries no identity (two different dark rooms
are within a few percent of each other) and it is not a room, so it is not a
neighbour worth showing. **A cut whose picture has ≤ 3 distinct colours is
rejected.** This is cheap: a real screen's fifth colour appears in its first
few pixels.

**2. CUTS COME IN BURSTS, AND ONLY THE LAST ONE IS A SCREEN.** The gap between
consecutive cuts is **112 cuts at ≤ 5 frames and ZERO at 6** — the natural break
is exact, not chosen. The town entry is four cuts three frames apart (2263,
2266, 2269, 2272) and the first three are the wipe. Caching one of those puts
**a blend of two rooms in the margin: real pixels, in the wrong place**, which is
the one thing this feature must never do.

**So a cut is believed only after surviving 5 frames without another cut.** The
screen is identified with the picture **at** the cut — that is the camera's
origin, and the only view of a screen that will ever match another visit — and
the margin is a few frames late. The gap histogram is the justification: 127 of
239 cuts are believed, 112 are discarded as transition stages.

**3. THE DIRECTION IS THE ONE FROM THE FIRST CUT OF THE BURST.** The player is
walking when a transition *begins* and the direction is usually gone by the time
its later stages are seen: the transition at frames 2238..2272 has DOWN held at
2238 and nothing held at 2263..2272, because the game swallowed the input for
the duration of the wipe. Taking the last stage's direction loses the edge
entirely. **Keep the first cut's direction.**

### 21.4 Identity needs a tolerance — and the tolerance moved

On the **209 cuts that are not fades**, the distance from each cut to the nearest
already-cached screen is sharply bimodal:

```
  0.0 -  0.5%   111      <- exact revisits
  0.5 -  1.0%    10
  1.0 -  2.0%     7
  2.0 -  3.0%     3
  3.0 -  5.0%     0      <- EMPTY
  5.0 -  8.0%     2
  8.0 - 12.0%     4
 12.0 - 101%     72      <- new screens
```

**Every revisit lands at 3.00% or less; every new screen at 12.00% or more.**
**Use 4.00%** — in the empty band, and on the conservative side of it, because
a false merge puts the wrong room in the margin and a false split only costs a
duplicate cache entry.

**THE 13.50% THAT AN EARLIER DRAFT RECOMMENDED WAS MEASURED OVER A SET THAT
INCLUDED THE FADES, AND IT MERGED FIVE SCREENS THAT ARE NOT THE SAME SCREEN.**
The screen count with the fades removed is 78 at 5%, 77 at 8% and **72 at
13.5%** — so the earlier claim that the count is "insensitive to the tolerance
across an eight-point range" was an artefact of the fades, and it does not
survive the correction.

**The exact fingerprint does not work, and that is worth knowing why.** The
picture never repeats: median lifetime **1 frame**, 924 distinct pictures in
14,434 frames. CIRAM is no better — 924 snapshots, because the game repaints a
nametable column every ~8 frames even when nothing has changed (research §18.5).

### 21.5 How many screens, and how much memory

**47 distinct screens and 23 known edges** over the whole 14,434-frame
playthrough (the 27 block addresses in the ROM are a ROM-side upper bound, not
a count of what a player visits). **23 edges is not many**, and the reason is
the recorded playthrough, not the feature: that vector moves in **short taps** of
8–16 frames, so most of its screen changes are the game's own — the story, the
naming screen, the dungeon load, the death and restart — and the player is not
holding a direction at them. **A cut with no direction held records no edge**,
because a teleport, a warp and a respawn all look like one, and a false edge
puts a room in the wrong place. A played session with sustained walking would
learn far more.

At 1 byte/px a screen is 61,440 bytes, so 47 is **2.9 MB**. The cap is 96 slots
(5.6 MB) with least-recently-used eviction, because an unbounded cache is a
leak that only shows up after two hours of play.

**Store the BACKGROUND only.** The picture includes the player's sprite, and
freezing it into the margin is a bug that looks like a feature.
`cyc_render_capture_background()` / `cyc_render_background()` give the
background alone.

### 21.6 What `$6C` is, and why it is not the answer

Research §7.5 established that `$7DF0` in save block 2 is a **map / scene id**,
kept in zero-page **`$6C`**. That looks like a free screen identifier.
Measured over the same 14,434 frames it is **too coarse**: **8 distinct
values**, 18 contiguous segments, median lifetime 338 frames. It distinguishes
areas — dungeon, overworld, town, menus — and it **does not change at a screen
cut**. It is the *map*, which is exactly what a save file needs and not what
this feature needs. Recorded here so nobody re-derives it: **there is no
per-screen id in RAM that this project has found.**

### 21.7 The engine capabilities the feature depends on

All verified at pinned revision `2b4fcdb`, all in `runner/cyc/`:

| Mechanism | Symbol | File | What it does |
|---|---|---|---|
| Presented width | `cyc_video_request_width(int)` | `cyc_video.h:37` | Wider canvas (256–864, even). Queues if a window exists; applies at `cyc_sdl.c:1477`. |
| Compositor hook | `cyc_render_set_compositor(fn, user)` | `cyc_render.h:49` | Hands a `width×240` ARGB canvas plus the native 256×240 picture. Nonzero = "I painted it"; 0 = the engine pillarboxes. |
| Draw sprites | `cyc_render_sprites(out, w, h, native_x0, bg_opaque, place, user)` | `cyc_render.c:108` | OAM into a wide canvas. |
| Read the map | `cyc_render_nametable(ppu_addr)` | `cyc_render.h:85` | Mirroring-aware CIRAM read. |
| Read colour | `cyc_render_palette(int)` / `cyc_render_color(int)` | `cyc_render.c:90,92` | 6-bit index → ARGB. |
| **Machine's own frame** | the `native` picture handed to the compositor | `cyc_render.h:49` | The PPU's real 256×240 output for this frame, sprites included. **This is the feature's ground truth.** |
| Isolated guest calls | `cyc_mod_isolate_begin/end`, `cyc_mod_call(routine, regs)` | `cyc_mod.h:87–96` | Runs guest code with no clock, then restores the machine bit-for-bit. |
| Memory access | `cyc_mod_peek/poke`, `cyc_mod_regs/set_regs` | `cyc_mod.h:59–85` | CPU RAM, PRG RAM, cartridge RAM. |
| Host extras | `CycHostExtras` — `input`, `present`, frame callbacks | `cyc_host_extras.h:81` | Input callback already exists (it backs the playthrough recorder). |
| Mod packaging | `manifest.toml` + `NES_MOD_CONSTRUCTOR` + `nes_mod_register_activation_plugin` | `docs/MOD_PACKAGES.md` | Data-only `.nesmod`; native code is statically linked, activated by stable plugin ID. |
| Mid-frame observer | `hw_observe_line` + `cyc_run_observer` | `hw.h:55–70` | Host callback at an instruction boundary *inside* the frame. Stock, unpatched. |

**Critical constraint: at width 256 the compositor is not called at all.** A
"wide canvas" test at native width silently does nothing, and looks like a
passing one.

**Critical trap:** `cyc_render_sprites` hard-rejects `py >= 240` and
`cyc_render_color` hard-references `hw_frame_lines[239]`. **Extra columns are
fine; extra rows are not.** A taller-than-240 canvas cannot host a sprite through
that helper.

**Do not use `cyc_render_line_scroll_y()` to say WHERE a line is.** It reports
the row the PPU fetched **+3 coarse rows wrong on 144 of 192 playfield lines**
on this cart (research §4.11.1) — 24 world pixels, varying by line, so no
constant offset fixes it. Anything that re-expands the playfield from it is
broken.

**The map model uses it for one thing only: the frame-to-frame DIFFERENCE** the
camera's movement is counted from, and a constant per-line error cancels in a
difference. **It does not use it to decide which lines are the map's** — that is
decided by the horizontal accessor, which is sound (§20.9). A map-line test
built on the vertical accessor accepted 25 of the 192 playfield rows on 38 of 50
sampled frames.

### 21.8 The screen builder, and why the obvious design was wrong

**The obvious design** — decode the neighbour's block out of PRG and re-render
it — has three problems, and each one is disqualifying on its own:

1. **You cannot find the block.** The address is an immediate operand, and the
   adjacency is not in data at all.
2. **You cannot re-render it correctly.** `cyc_render_chr` reads through the
   *live* CHR mapping and colour comes from live palette RAM, both of which
   belong to the screen the player is **on**. If the adjacent screen uses a
   different CHR bank or a different palette blit, you render the right tiles in
   the wrong colours.
3. **You would be reconstructing**, which is forbidden (§21.9) and which this
   project's own documented history says does not work on this cart.

**The block format.** The rectangle drawer at `$81F0` reads a self-describing
ROM block:

```
+0  lo ┐ pointer to +2  (self-referential: the block points at its own W byte)
+1  hi ┘
+2  W    width in tiles
+3  H    height in rows
+4  …    W×H tile bytes, each added to $06FE at draw time
```

The drawer advances the source past the 2-byte pointer before reading `W`,
which is why `($8E)` lands on `W` and why the zero-page row-width `$72` reads
**32**: the town header is `D2 99 20 20` at CPU `$99D0` / file `0x259E0`, so
`($8E) = $99D2` and `$72 = $20`. **The pointer points at the width byte, not at
the tile data.** Draw any of this wrong and you will read `$D2` as a width.

The drawer writes with a **hard-coded destination stride of 32**, so it cannot
express a row wider than the nametable. Across a 14,434-frame playthrough the
width byte took the values 12, 26, 28, 30, 32 and **never exceeded 32**; only
32-tall blocks are map screens.

**How a screen is actually drawn.** Bank `$26`, `$80F5` — this is the entire
screen builder, and there is no loop:

The builder at `$80F5` (listing omitted) loads block-header immediates into `$8E/$8F`, sets the destination to `$2000` via `$8C/$8D`, `JSR $81F0` draws the block, then loads the next block's header the same way — the block address is a hard-coded immediate operand, and one draw sequence emits several blocks.

`$8E/$8F` is the source, `$8C/$8D` the destination. A screen's block address
is a **hard-coded immediate operand**, and one draw sequence emits several
blocks — the map screen plus smaller UI overlays.

**The measurement that kills the lookup-table design.** An earlier draft of this
project said: *find the location → block lookup table; every other decision
depends on it.* **There is no such table.** Across the whole 256 KB PRG:

| query | result |
|---|---|
| `LDA abs → STA $8E → LDA abs → STA $8F` | **32 sites**, 27 distinct block pointers, in banks `$24`×1, `$26`×25, `$27`×6 |
| any **indirect** load into `$8E/$8F` — `(zp),Y`, `abs,X`, `abs,Y`, `(zp,X)` | **0 of 4 forms.** The source is never table-driven |
| `LDA #imm → STA $6C` (setting the map id to a constant) | **0 sites.** The id is never assigned literally either |

The one indirect dispatch that looked promising — `AND #$1F` then `JSR $817C` at
bank `$26 $8342` — is **a PPUCTRL helper**, not a table:

The `$817C` dispatch is a small PPUCTRL helper (listing omitted): OR `$80` into `$01`, store to `$2000`, RTS.

So the mapping from map location to screen block is **compiled into the code**.
Reverse-engineering which screen is east of which one is open-ended work, and it
is **not** something to build a feature on.

### 21.9 What a widescreen feature must NOT be

- **Not a "reveal."** The PPU generates exactly 256×240. Nothing is hidden
  outside it; the rest is backdrop padding.
- **Not a reconstruction.** Do not re-expand the playfield from nametable + CHR
  + scroll. Do not accumulate frames. Do not cache anything **by camera
  position** — that is the world cache this project built, shipped and deleted:
  the camera wraps, so one column was cached at two world positions and the
  margins showed real map tiles at the wrong offset. **A margin showing real
  pixels in the wrong place is worse than a margin showing nothing**, and it is
  invisible to any gate that checks colour rather than position.
- **Not a wider continuous world built by re-expansion.** The map model (§20)
  reaches the map's own pixels without reconstructing anything, which is the
  difference.

### 21.10 Why the screen cache is not the world cache that was deleted

The deleted cache was keyed on **`camx >> 3`** — a camera-derived coordinate.
The camera wraps, so one column was cached at two world positions and the
margins showed real map tiles at the wrong offset. **This cache is keyed on
screen identity**, which is a property of the content and cannot alias. That
distinction is the whole difference between the two, and it is the first thing a
reviewer will ask about.

The cached pixels are *the machine's own output*, so they are correct in that
screen's CHR and palette by construction. **Problem 2 of §21.8 does not exist
for this design** — which is why the CHR/palette question is no longer on the
critical path.

### 21.11 The verification approach, and the order it goes in

An earlier draft prescribed a per-frame *seam gate*: reconstruct the canvas and
compare against `cyc_render_background()`, declining above 2%. **That gate has
nothing to gate in this design**, and pretending otherwise is how a plan becomes
unimplementable. A seam gate validates a reconstruction; there is none here. The
centre is the machine's own pixels copied verbatim.

What actually needs verifying, in this order:

1. **The centre is bit-identical to the unmodded game.** Copy `native`; assert it.
   The most important claim and the easiest. **MEASURED**: the centre 248
   columns of a 518-wide frame against the unmodded crop, **0 differing pixels
   of 55,056**, max per-channel difference 0.
2. **A margin is a real screen from this run.** Screenshot the machine as it
   *enters* screen Y having come from X, and separately screenshot the margin
   while standing on X after that traversal. **The two pictures of Y must be
   identical.** A real end-to-end test that needs no reference image.
   **MEASURED for one case**: the right margin at frame 2400 matches the
   machine's own picture at frame 2271 at **0.000%**. The general case is not
   yet swept.
3. **An unknown neighbour declines.** A screen with no recorded edge in the held
   direction must show backdrop, not stale pixels.
4. **The status bar does not appear in the margin.** It is pinned at world x 0
   and is not part of the adjacent screen.
5. **The feature is presentation only.** `--frame-log` on and off must be
   byte-identical; `--screenshot` must stay 256×240. 81,295,212 bytes over 600
   frames is the established baseline for the crop.
6. **The learned map does not lie.** After a long playthrough, assert that every
   recorded edge was recorded at a real cut with a direction held. A wrong edge
   puts a screen in the wrong place, which §21.9 calls the worst outcome there
   is.

**Prove the harness can see the effect first.** A negative result from a test
never watched a positive is not a negative result — check test 2 against a
*known* screen pair before believing it fails.

For the **map model** that shipped, the equivalent gates are the ones in §20:
the gate that compares the strip against the picture at the camera's own
position on every frame (§20.9), the margin's provenance measured against the
frame that drew each column (§20.4), and the extent measured at every aspect
(§20.5).

### 21.12 The two things that were measured wrongly before, and are now known

1. **"768 of 768 columns agree" was circular.** It compared the world buffer
   against the nametable in exactly the way the buffer was written, so it could
   only ever agree. It was a self-consistency check presented as a
   verification, and it is what made the broken indexing look sound.
2. **The art's pixel offset between two frames is the scroll's difference plus
   one.** The scroll is set in vblank, so a frame is drawn with the scroll the
   frame before it set, and the camera moves a pixel at a time. Any comparison
   of two frames has to search that offset (`tools/ws_overlap.py` does).

### 21.13 The two lessons from the two things this project got wrong here

Both are worth reading before writing any of this, because both look like
success:

1. **A margin that shows real pixels from the wrong place is worse than a
   margin that shows nothing.** The world cache passed every colour-based check
   and shipped real map tiles at the wrong offset, because the camera wrapped.
   Check **position**, not colour.
2. **A wrong bank offset decodes into plausible instructions.** `$F443` once
   read as `EE 28 00 00 EF 30`. Verify a disassembly across a whole routine,
   and re-derive the offset from the formula rather than from a number someone
   wrote down.

### 21.14 Reference implementations read before writing any of this

- `~/Documents/Super Dodgeball Recomp/src/sdb_host_extras.c` — the host-extras
  structure, the seam gate (read it to understand what a gate is *for*, even
  though this design does not need one), and the camera-clamp bounds. Its
  `sdb_ws_in_bounds()` guard is the shape worth copying.
- `github.com/mstan/SuperMarioBrosNESRecomp` — `src/smb_ws_world.c` (isolated
  guest calls) and `src/game_widescreen.go`. The engine's
  `docs/CUSTOM_RENDERER.md` is the contract.
- `github.com/mstan/MetroidNESRecomp` — the closest sibling for HUD
  re-anchoring and off-screen retirement.

### 21.15 The mod package, and the two decisions in it that are load-bearing

**The manifest exists**: `mods/packages/crystalis.widescreen/1.0.0/manifest.toml`,
following `mods/packages/crystalis.overscan-crop/1.0.0/manifest.toml` and the
sibling's `super-dodgeball.widescreen` for the shape. Two decisions in it are
load-bearing and were taken from the sibling's mistakes:

- **Widescreen implies the crop**, so both features carry
  `exclusive_group = "display-mode"` and are mutually exclusive. The manifest
  format has no feature dependency, so a companion left as its own feature is
  enabled on its own and does nothing — which looks exactly like a feature that
  does not exist. The sibling paid for that twice.
- **The adjacent screen is an OPTION, not a second feature**, for the same
  reason.

The widths are the **cropped** ones — 394 / 518 / 790 from 222 rows — because
the engine's own modes (426 / 560 / 854) are the 240-row figures and would
silently ship 34:9 against a cropped picture. `group = "Display"`,
`exclusive_group = "display-mode"`, `default_enabled = false`.

Options — **fewer than you think, and each one needs a reason**:

| option | values | why |
|---|---|---|
| `aspect` | stock / 16:9 / 21:9 / 32:9 | The only axis that changes anything. Widths are computed from the **cropped 222 rows**, not 240: **394 / 518 / 790**. Using the stock widths against a cropped height silently ships 34:9. |

**There is no `preview` option**, and there was never a second feature: the
manifest format has no feature dependency, so a companion left as its own
feature is enabled on its own and does nothing — which looks exactly like a
feature that does not exist. The sibling project paid for that twice.

**"Stock" means the crop with no wide margins**, and it is implemented: the
compositor is not installed at all, the width goes back to 256, and the result
is the crop on its own. The label says so, because "Stock (256x240)" would be a
lie — the crop is applied whether the frame is widened or not.

Do **not** add a `hud: edges|center` option yet. The status bar is pinned at
world x 0 and lives in the native 256 columns, so it does not move; the question
only arises if the HUD is later moved out of the centre.

The host extras file is `src/crys_host_extras.c`. It already has the `present`
callback, the crop and the recorder; the compositor's own code is
`src/crys_ws.c`, added to `CMakeLists.txt` alongside it.

### 21.16 Three things that made the margin flicker, and what fixed each

Testing by playing it, not by looking at frames, found three things that all
came down to the feature switching itself off:

1. **A frame the gate declined used to pillarbox.** The engine then presented
   the stock 256-column picture for that frame — a change of width for a frame,
   which is a flash. Now a frame the gate declines has **no margin**: the canvas
   stays wide, the margins are backdrop, and the picture in the middle is the
   machine's own, exactly as on every other frame.
2. **The world was thrown away too readily.** The game redraws its screen as it
   goes, and a redraw changes a lot of the picture at once, so a bar of "half
   the columns disagree" cleared the world several times a walk — and every
   clear took the map the margin had learned with it. The bar is now "the
   picture matches NOTHING at any offset", and the world is a memory: losing it
   is worse than keeping a column that is a few frames out of date.
3. **The margin's extent was measured from the wrong place.** The margins start
   at the **view's** edges, which are 32 columns from the camera, not one.
   Measuring the run from the camera measured the view's own columns, and the
   east margin came out empty every frame while the west margin's limit was a
   single column.

After those, over the whole 3,900-frame town walk: **0 pillarboxed frames**,
the world empty on 142 of 3,900 (the door transitions, where the map really does
change), and the margin's extent steady from frame 3,360 to the end instead of
flipping between the two sides.

### 21.17 The window's size is asked for once

A capture made in the window showed the 21:9 picture **squashed** into a
248-wide window, with 81 rows of uninitialised texture memory below it.

The engine's `ensure_texture()` recreates the texture when the picture's size
changes and updates the renderer's logical size — but **the window itself is
only resized when the SETTINGS change**. So a picture that changes size is
scaled into a window of the old size, and the rows the new texture was not
written into show as whatever was in the memory.

**This is not an engine bug to patch. It is this project changing the picture's
size when it did not have to.** The sibling project asks for a **fixed width
once**, when the feature is enabled:

```c
cyc_video_set_mode(NES_VIDEO_STOCK);
cyc_video_request_width(s_ws_fixed);
```

and never touches it again. The window is therefore created at the right size
and stays there, and the engine needs no patch. This project was asking for the
width **every frame**, following the camera's pannability, which changed the
presented size mid-run.

So: the width is asked for once, when the feature is enabled; the camera's
pannability decides only whether the **margin** is painted; and the engine's
window is left alone. The whole run presents one size:

```
present: width 526 (stock), 150 composed, 0 pillarboxed, 0 native
the picture's size over the whole run: {(518, 222)} over 150 frames
```

### 21.18 The reconstruction gate, and the three things that had to be right

**This is the record of the design that was replaced, and the diagnostic it
names no longer measures what it says.** The reconstruction of the playfield
from the frame's own nametable, CHR, palette and per-line scroll, against the
machine's own background capture, was:

```bash
CRYS_WS_RECON=2600 ./build-cycle/nes_game \
  "roms/Crystalis (USA, Europe).nes" --frames 2620 \
  --input tmp/town_walk/repro.input --ram-init zeros
# crys: widescreen reconstruction vs the machine's own background:
#       188 of 61440 pixels differ
```

**The diagnostic now names the frame directly** (`CRYS_WS_RECON=<frame>`), and
what it prints is the **gate's** verdict rather than the reconstruction's:

```bash
CRYS_WS_RECON=2920 ./build-cycle/nes_game \
  "roms/Crystalis (USA, Europe).nes" --frames 2930 \
  --input tmp/town_and_outside/repro.input --ram-init zeros --mods-root build-cycle/mods
# crys: the map strip against the machine's own background: 0 of 713 pixels differ
# crys: the map holds 400 columns: 0 west of the view, 400 east
```

**713 is every cell the gate samples** (23 rows × 31 columns), and **0 of them
disagree** — the strip and the machine's own picture agree everywhere the
camera has been. It is a number that can be wrong, and it is the check that the
map position is counted right.

**0.30%** on three town frames (188 / 184 / 197 of 61,440), against the sibling
project's 2% gate. Most of the remainder is the PPU's eight-column left clip.

**That reconstruction is not in the tree any more**, and the diagnostic printed a
constant for a while after it went: `crys_ws_compositor()` returns 0 and paints
only the margins, so the line that reported the disagreement count was reporting
a constant. **A diagnostic that cannot fail is not a diagnostic**, and the one
that replaced it reports the **gate's** verdict instead — the map strip against
the machine's own background at the camera's own position, made **before** the
frame's fill so that it compares the picture against what earlier frames put in
the strip (§20.9). That number can be wrong, and it is the check that the map
position is right.

**Three things had to be right for the old reconstruction, and none of them was
obvious:**

1. **The frame, not the state.** The live accessors return the NEXT frame's
   nametable, palette and CHR at a frame boundary, because a game writes them
   in vblank. With the live ones, 34,513 of 61,440 pixels differed and NO
   combination of the tile, attribute, pattern or page conventions fixed it.
   The patched `cyc_render_frame_*` accessors are not optional for this.
2. **The page bit is wrong for the status bar.** The MMC3 IRQ handler at
   `$F443` rewrites `$2006` mid-frame, zeroing v's high bits, so the bottom
   band is drawn from page 0 while the accessor reports page 1. The two are
   told apart by their mask, and the gate judges the map rows only.
3. **The tile's column is the world column, `(wx >> 3) & 31`, not the native
   offset.** The PPU's coarse X is five bits plus the page bit, so the tile it
   fetches is always one of the nametable's OWN 32 columns.

### 21.19 What is still open, and what is not

**This list is the neighbour-screen design's.** It is kept because the
measurements are real and they are how that design was decided, and because the
questions it asked — does a screen come back with different graphics, how long
does a cut take, how many screens are there — are worth having answered even
though the feature that asked them was replaced.

**What was settled, for the design that was replaced:**

1. ~~**Cut detection.**~~ **DONE, scored, and live-validated at the time**
   (§21.3): 15% residual after a ±4 px two-axis translation search; 12/12 known
   cuts, 0/270 known pans; 1.02 ms/frame. **The C detector is not in the tree
   any more** — the map model does not look for screen changes at all.
2. ~~**Identity tolerance.**~~ **DONE** (§21.4): gap 3.00–12.00%, use **4.00%**.
   The 13.50% an earlier draft recommended was measured over a set that included
   the fades and merged five screens that are not the same screen.
3. ~~**Fades, transition bursts and the direction.**~~ **DONE** (§21.3.1): a cut with
   ≤ 3 colours is a fade; a cut that does not survive 5 frames is a transition
   stage; the direction comes from the first cut of the burst.
4. ~~**How many screens.**~~ **DONE** (§21.5): 47, 2.9 MB, 96-slot LRU cap.

**What was settled for the map model that shipped**, and it is a different set:

5. **The centre is bit-identical to the unmodded game** — **MEASURED**: the centre
   248 columns of a 518-wide frame against the unmodded crop, **0 differing
   pixels of 55,056**, max per-channel difference 0.
6. **The margin's art is the machine's own picture, at the right map column** —
   **MEASURED**: the east margin at frame 2920 is the native block's columns
   104..238 at frame 2760, and the offset the arithmetic predicts beats every
   other one at 20 of 21 candidate frames (§20.4).
7. **The gate passes on 3,898 of 3,900 frames**, and it now compares **twice as
   many** of the strip's cells as it did before §20.9's map-line fix (§20.9).
8. **The margin's extent is the map's, and it is contiguous with the picture**,
   at 16:9, 21:9 and 32:9, and it follows the camera as it walks (§20.5).
9. **The reported artefact is gone**: the east margin went from 128 of 135
   columns of a mirrored house to 0 of 135 (§20.6).

**What is still open, for the map model**, is §20.7: the map ahead is black until
the game draws it, and the vertical origin is not tracked the way the horizontal
one would be. **And one question this design raised that the map model does not
answer**: does the machine re-enter one screen with *substantially* different
graphics — a door opened, a bridge down, a flag toggled? The worst same-screen
revisit across 14,434 frames is **3.00%**, which is animation phase, so **no such
case was exercised**; the risk is **unmeasured, not absent**. The map model does
not cache screens, so it is not exposed to it — but the map's art changing under
the camera's feet would be, and that is what `crys_ws_conflicts` counts.

## 22. Another implementation, read as a model: RCRness's adaptive widescreen

**What this is.** `NJH-1001/RCRness` PR #1 — "Add experimental enhanced renderer
and adaptive widescreen", merged 2026-10-23 — adds a widescreen mode to a River
City Ransom recompilation. Its author, `mstan`, is the author of the `nesrecomp`
engine this project is built on, and the source is public and ROM-free. It is
the closest thing to this feature that exists, so it was read as a model.

**The short answer: the architecture is better, the engine half transfers
completely, and the data half does not — because its enabler is a property of
the cartridge that Crystalis does not have. Both halves were measured.**

### 22.1 What it actually does

Four things, in one file (`rcr_widescreen.c`, 440 lines).

**1. It decodes the authored world out of the ROM into a world cache.**

> The scrolling-room directory is fixed-bank C599, three bytes per room.
> C602..C704 contains seven-byte page descriptors. C230 streams twenty rows of
> tiles, C41C streams the attributes; both reference owner-ROM bank 0..3.

The cache is indexed by **absolute world x**, not by the camera:

```c
static uint32_t bg_pixel(int wx, int y, int *opaque) {
    if (wx < s_left || wx >= s_right || y<32 || y>=192) return 0xff000000u;
    int p=wx/256, tile=s_tiles[wx/8][y/8], pal=s_attributes[wx/8][y/8];
```

**So there is no counting and no aliasing**: the map's position is an index, not
a reconstruction. That is the single most important property of the design.

**2. It renders the cache in world space and lets the native picture own the
centre.**

```c
for (int y=32; y<192; y++) for (int x=8; x<256; x++) {
    int px=play_x0+x;
    if (px>=0 && px<width) out[y*width+px]=native[y*256+x];
}
```

The margins come from the decoded world; the playfield is the machine's own
picture, byte for byte. **That is the rule this project already holds** (§20.4),
independently arrived at.

**3. It gates the decode against the machine.** The decoded terrain is rendered
at the camera's own position and compared with the native picture, pixel for
pixel, and `terrain_diffs` must be 0:

```c
for (int y=32; y<192; y++) for (int x=8; x<248; x++) {
    uint32_t color=bg_pixel(s_camera+x,y,&opaque);
    s_terrain_pixels++;
    if (color!=native[y*256+x]) s_terrain_diffs++;
}
```

**This is the same gate as this project's seam gate, in a stronger form**: it
compares the *source* against the machine, not the margin against a prediction.

**4. It decodes sprites in world space too — and it widens the guest.** The
metasprite bytecode at `$ED0E` is re-implemented host-side so actors can be drawn
beyond the screen, and the guest's screen-dependent reads are intercepted at
four addresses to widen the hitbox origin, the activation test and the
replacement-spawn positions.

**So the guest is modified.** That is a real behavioural change, and the PR
carries its own bug report about it: a left-edge damage regression, and the fix
that clamps the hitbox origin at zero so the game's unsigned-subtraction borrow
cannot reject the player's own hitbox at the room's start.

**And the camera comes out of RAM**: `camera() = (g_ram[0xdc] | (g_ram[0xdd] << 8)) - g_ram[0x3b];`

### 22.2 What transfers, and it is all of the engine

The PR ships a 949-line engine patch. **It is explicitly a backport** — "the
original SMB renderer API backports (`36e02ce`, `86e0a8b`)" — into their older
fork of the engine. **This project's pinned submodule already has those APIs,
natively**, and the signatures match:

| the PR's engine call | this project's pinned engine |
|---|---|
| `ppu_renderer_set_custom_render(fn, NULL)` | `cyc_render_set_compositor(fn, user)` — `cyc_render.h:49`, **identical signature** |
| `ppu_renderer_set_sprite_suppress` | `cyc_render_sprites(...)`'s placement callback — `cyc_render.h:124` |
| `ppu_renderer_background_opaque(x,y)` | `cyc_render_capture_background` / `cyc_render_background` — `cyc_render.h:64` |
| `nes_video_set_aspect_mode(...)` | `cyc_video_set_mode(...)` — `cyc_video.h:29` |
| `nes_video_on_window_resized(w,h)` | `cyc_video_window_resized(w,h)` — `cyc_video.h:45` |
| the frame's own nametable / CHR / palette | `cyc_render_frame_nametable` / `_chr` / `_color` — `cyc_render.h:101`, which is this project's `001-frame-state-capture` |

The width table is the same too: stock 256, 16:9 426, 21:9 560, 32:9 854, plus
fit. **So the engine half of that PR is already here, and the widescreen feature
already uses it.** §21.7 recorded that; this is the confirmation.

**Three of its rules should be adopted here whatever else is decided:**

- **"The native pass remains authoritative for live door/text edits, IRQ splits
  and other transient background changes."** The decoded world is the *base*; the
  machine's live pixels win inside the playfield. This project holds this
  already, in a different way (§20.4's gate).
- **"Single-screen rooms retain their native composition; neighbouring
  nametable data is never repeated to fill those margins."** A margin must show
  the *world*, never a plausible-looking repeat. This is §21.9's rule, and it is
  worth adopting in this project's own words.
- **It labels the whole thing experimental**, in the option usage, in the
  startup message and in the docs. That label is correct, and this project's
  feature should carry it too.

### 22.3 What does not transfer, and it is the whole of the enabler

**RCR's world cache is populated from a clean ROM-side directory.** For
Crystalis there is none, and that was measured three ways, on the town's own
streamed columns (§20.6.2) and against the 256 KB PRG:

| search | result |
|---|---|
| the streamed column (30 bytes) as a contiguous run | **0 matches** — and not even a 4-byte prefix anywhere |
| the nametable's **row** (32 bytes) as a contiguous run | **0 matches** for rows 0–23 (rows 24–27 are all-`$FF`, so they match everywhere) |
| the whole 32×30 nametable as a 960-byte run | **0 matches** |
| the column at the drawer's **stride of 32**, tolerating 4 animated tiles | **0 positions** |

So **the map's tile data is not stored as plain nametable data in the ROM.** It
reaches the nametable through the `$6000` window, which the game's own routine
refills from a computed ROM pointer (§20.6.2), and the map's chunk sequence is
**compiled into the screen builder** — §18.8 already measured that there is no
table of block pointers (the longest run of distinct pointers is 3). A host-side
decoder would have to reverse that encoding from scratch.

**And the camera is not in RAM either.** RCR's `camera()` is two RAM bytes;
here the map's position has to be **counted**, and counting is where the
aliasing came from (§20.4 — the scroll's nine bits name a cylinder: a 65-tile
map, a 64-tile scroll).

**MEASURED.** Over the town's walk (211 frames, the counted `map_x` running
5..257 through 128 distinct values), **no** RAM byte, word or dword equals the
camera's world x, or the camera's world x plus any constant in ±1024, on more
than 90% of the frames. **The absolute map position has to be counted here, and
it would have to be counted even in a world-cache design.**

> **RETRACTED — see §22.10.** "The camera is not in RAM" was wrong, and the
> search was wrong with it: it looked for the camera's **raw** value and for a
> **word** equal to it, and the camera is **at `$34` and `$36`** — one byte
> each, in the game's own units, and not the counted value. **`$34` equals the
> counted `map_x` on 1,674 of 2,999 frames** and `$36` equals `map_y` on 1,633,
> differing exactly at the screen changes where the count re-anchors.
> **⇒ THE POSITION CAN BE READ, NOT COUNTED**, which removes the aliasing
> class outright, and the game's expansion can be asked for a column.

**And the guest widening is not wanted here, and is not needed.** RCR needs it
because their wide view shows *actors* beyond the screen, so the guest's
hitboxes and activation have to agree with what is visible. A Crystalis margin
that shows terrain the camera has not reached changes nothing about what the
guest believes is on screen, so the guest can stay untouched — which is a rule
this project holds (§21.9) and a rule this project's own verification depends on
(the frame log is byte-identical with the feature on and off).

### 22.4 The verdict

**The architecture is better, and the data source is the reason.** A world cache
indexed by absolute world x would remove three of this feature's four known
weaknesses at once — the staleness, the ~50% fill, and the aliasing — and would
add the map ahead, which no amount of counting can. **But the architecture alone
buys almost nothing, because all three of those weaknesses come from the source,
not the structure.** Our margin is filled from the machine's own picture; a
world cache filled from the same picture has exactly the same staleness, the
same band limitation and the same need to count.

**So what that PR is, for this project, is a specification of what a finished
feature looks like** — a world cache, a native-authoritative centre, a
pixel-for-pixel gate against the machine, and an experimental label — **and the
demonstration that the engine supports all of it.** The two things it needs that
this cartridge does not have are **a decodable world** and **an absolute
camera**, and both are now measured absent.

**The honest summary: it is a better design, it is fully supported by the engine
we already pin, and it is not a drop-in — because its enabler is a property of
the cartridge.**

### 22.5 The three ways forward

**A. Decode the map from the ROM (the PR's way).** Build a host-side decoder
for the map's encoding — the `$6000` window's source pointer, the chunk
sequence, the attributes, the per-chunk CHR and palette selection — then a
world cache indexed by absolute world x, the native picture over the centre, and
the PR's pixel-for-pixel gate. **This is the only route that gives the map
ahead and the map's full height.** It is a reverse-engineering project with a
bounded and checkable goal: the decoded cache must reproduce the native picture
pixel for pixel wherever they overlap, which is the whole visible playfield,
and that is checkable every frame.

**B. Ask the game's own decoder (the inverted route).** The game already decodes
the map into the `$6000` window and streams a column every four frames. The
engine's isolated-call facility (`cyc_mod_isolate_begin/end`, `cyc_mod_call`,
`cyc_mod_poke`) can call guest code outside the frame. If the game's refill
routine can be called with a chosen column index, then the map ahead is whatever
the game itself would draw — **no format to reverse-engineer, and it cannot be
wrong about the art.** The costs are real and named: it writes guest RAM (the
window) and switches a PRG bank, both of which must be saved and restored; the
routine's calling convention is not yet known; and it must be *proved* not to
advance anything, because the frame log's byte-identity is the guarantee that
the feature touches no guest state.

**C. Narrow the claim, and ship what is measured.** The margin shows the map
the camera has walked over, at the camera's band, as the machine's own pixels at
a counted position. That is **correct today**: the centre is byte-exact, the
gate passes 3,898 of 3,900 frames, and the reported artefact is gone (§20.6).
The claim becomes "the map behind you", the staleness and the ~50% fill are
documented rather than fixed, and the feature ships as it stands.

**What is worth doing under every option:** the two rules from §22.2 that
transfer (never repeat neighbouring data to fill a margin; label the feature
experimental), and the PR's stronger form of the gate — compare the *source*
against the machine, not the margin against a prediction.

### 22.6 The first result: the architecture is already ours

**RCRness's design is a world cache indexed by absolute world x, with the native
picture copied over the centre and the cache gated against the machine.** The
first two are already here: `src/crys_ws.c` holds the map's pixels in a
**2048×240 strip at the map's own counted positions**, with a `s_known` mask,
and the centre is byte-exact native.

**So adopting the architecture changes nothing here. Only the SOURCE differs** —
RCR fills its cache from the ROM, this project fills it from the machine's own
picture. And the source is where all four of this feature's weaknesses come
from: the staleness, the half-empty margin, the missing map ahead and the
counting. A cache filled from the same picture has the same four.

**⇒ The PR's value to this project is not its architecture. It is (1) the
confirmation that the engine supports all of it, (2) the stronger form of the
gate, and (3) the specification of what a finished feature looks like.**

### 22.7 The second result: the map's data is NOT in the ROM as plain bytes

**MEASURED, five ways**, against the town's own streamed columns (§20.6.2) and
the 256 KB PRG:

| search | result |
|---|---|
| the streamed column (30 bytes) as a contiguous run | **0 matches** — and not even a 4-byte prefix anywhere |
| the nametable's **row** (32 bytes) as a contiguous run | **0 matches** for rows 0–23 (rows 24–27 are all-`$FF` and match everywhere) |
| the whole 32×30 nametable as a 960-byte run | **0 matches** |
| the column at the drawer's **stride of 32**, tolerating 4 animated tiles | **0 positions** |
| a 25-byte column with an **unknown** tile offset, tolerating 3 mismatches | **0 positions** |

**⇒ The map's tile data is not stored as plain nametable data in the ROM.** It
is expanded by the game's own code, one column at a time, as the camera walks.
**RCRness's "decode the authored world out of a clean ROM-side directory" is
therefore not available on this cartridge**, and route A of §22.5 — a host-side
decoder — would mean re-implementing that expansion.

### 22.8 The third result: the map has NO lookahead in the machine

**MEASURED.** The `$6000` window holds **exactly one** map column — the one
being drawn. Matching every one of the window's eight 32-byte slots against
every one of the nametable's 32 columns, over the town's walk:

```
frame 2382:  slot 1 ($6020) -> nametable column 31 (0/30 differ)
             every other slot -> no nametable column at all
frame 2390:  slot 1 ($6020) -> nametable column 29 (0/30 differ)
frame 2402:  slot 1 ($6020) -> nametable column 26 (0/30 differ)
frame 2450:  slot 1 ($6020) -> nametable column 22 (0/30 differ)
```

The other slots hold text (`$6040` holds the game's own strings), code and
zeros. **⇒ The game expands a column and draws it in the same frame. There is
nothing in the machine to show the map ahead, and the map ahead can only come
from running the game's expansion for a column the camera has not reached.**

### 22.9 The map's mechanism, now fully read

**THE DRAWER** (4 KB bank `$24`, PRG `0x241F0`), read instruction by instruction:

The drawer (listing omitted) reads W then H through `($8E),Y`, advances the source by 2 to the tile data, writes each tile plus the `$06FE` offset to `$2007` with destination stride 32, and decrements the row count — so a block is `[W, H]` plus W×H plain tile bytes, row-major.

**⇒ A block is `[W, H]` followed by W×H plain tile bytes, row-major, and every
tile is ADDED to `$06FE` — the screen's tile offset — before it reaches the
nametable.** The block is self-describing: its first two bytes are its own
width and height.

**⇒ WITH W = 1 THE DRAWER WRITES A COLUMN.** The source is then H consecutive
bytes, and the destination walks down one nametable column. **That is exactly
what the game's own writes do**: at frame 2382 the nametable's column 31 changed
at **rows 5–29** — 25 rows, one column — and the values are the bytes the game
had just expanded.

**THE EXPANSION** is in the **fixed bank**, and the trace names it: at frame
1843 the window's 30 bytes were written by `$EBF4` (every other byte) and
`$EDCF`/`$EDDB` (the pairs). The routine at `$EB91` computes its source pointer
from RAM:

The expansion's pointer setup (listing omitted) derives its source pointer/index from `$34`/`$36` (masking, shifting, adding `$10`), calls the shape expansion at `$EDBA`, then queue helpers, and finally writes the blit descriptor entry at `$6200,X`.

**⇒ THE MAP'S COLUMN IS EXPANDED BY THE GAME AT `$EB91`–`$EC41`, OUT OF A
DESCRIPTION IN THE ROM, AND THE RESULT GOES INTO THE `$6000` WINDOW.** §18.2
was right that `$C67D` is the animation blitter: the trace confirms its 30
bytes go to `$201F` — across a row, not down a column — which is the water's
animation, not the map.

### 22.10 A correction: THE CAMERA IS IN RAM

**§22.3 said the camera is not in RAM. THAT IS WRONG**, and it is wrong in a
way worth recording: the search looked for a RAM word equal to the camera's
world x **or that plus a constant**, and it did find the constant case — but
the camera variable is not a word, and it is not the camera's value either.

**THE CAMERA IS AT `$34` (X) AND `$36` (Y)**, in the game's own units:

```
($34 - map_x) & 0xFF:  $00 on 1,674 of 2,999 frames
($36 - map_y) & 0xFF:  $00 on 1,633 of 2,999 frames
```

and the frames where they differ are **the screen changes**, where the counted
position re-anchors. The camera does not wrap: `$34` tracks the counted
position across the town's whole walk, including the walk to `map_x` 257.

**⇒ TWO CONSEQUENCES.** The first is that the position can be **READ** from the
game's own camera rather than counted, which removes the whole aliasing class
of bug (§20.4) — the scroll's nine bits name a cylinder, and the game's camera
does not. The second is that **the expansion can be asked for a column**,
because it reads the camera.

### 22.11 The isolated call: the safe way to ask

**The engine already provides exactly the right facility**, and its contract is
the reason this is not a violation of the project's rule that a widescreen
feature must not touch the guest (§21.9):

> Between `cyc_mod_isolate_begin()` and `cyc_mod_isolate_end()` the machine is
> a scratch copy: the mod may poke RAM and call the program's own routines with
> `cyc_mod_call()`… No clock runs meanwhile… `cyc_mod_isolate_end()` then
> restores everything the calls and pokes changed — CPU, RAM, PRG/work RAM, CHR
> RAM, PPU, APU, mapper and FDS drive state, compiled-view validity — **bit for
> bit, so the game's time line is exactly as if nothing ran.**

**MEASURED: 256 calls to `$EB91`, one per value of the camera byte, all
returned, and every one of them produced the machine's own window unchanged** —
because the town's column is uniform, so the town's column is the wrong place
to look. The next step is to find the variable that selects the column, which
is what the sweep in `src/crys_host_extras.c` (`CRYS_WS_EXPAND`) is for.

**⇒ SO THE MAP AHEAD IS REACHABLE, and it is reachable SAFELY: ask the game's
own expansion for a column, in an isolated scope, and read the window.** The
art is the game's own, so it cannot be wrong about the art; the machine is
restored bit for bit, so the guest never sees the call; and the frame log's
byte-identity is the check that it did not.

### 22.12 THE RESULT: the map ahead, from the game's own decoder

**§22.5 offered three routes. Route B — ask the game's own decoder — is now
MEASURED, and it works.**

**THE EXPANSION CAN BE CALLED.** The routine at `$EB91` is called through the
engine's isolated scope, and it reproduces the machine's own window **exactly**
— the byte-for-byte match against the game's own window is the check that the
right routine was called.

**THE CALL IS SAFE, AND THAT IS MEASURED, NOT ASSUMED.** The frame log with
256 calls in it, against a baseline run with none:

```
the frame log with the isolated calls in it: byte-identical ✓ the guest never saw the calls
```

**⇒ The map ahead is reachable, in the game's own words, without touching the
guest.** That is a strictly better answer than RCRness's: RCR re-implements the
room format in the host and can be wrong about the art; this asks the game, so
it cannot be.

**WHICH VARIABLES SELECT THE POSITION.** A sweep that pokes one zero-page
variable at a time, over all 256 of its values, and records what the expansion
produced, against an oracle built from the frame log (every row the game ever
drew, with the camera at the time):

| variable | what it is | what the sweep found |
|---|---|---|
| **`$31`** | the screen | **128 values (`$80`–`$FF`) produce a row the game drew at frames 2402–2987** — i.e. a row the game had **not drawn yet** at the moment of the call |
| **`$34`** | the camera's X, in pixels | no change over all 256 values — **the row's 32 tiles span 32 columns, so a one-pixel change changes no tile** |
| **`$36`** | the camera's Y | 4 distinct outputs; the difference is `$36`'s bit 3, which selects the attribute base (`$EC19`) |
| **`$66`** | the pointer to the source plane | **178 distinct outputs** — it is the pointer, so it selects the data |
| **`$67`** | the attribute accumulator | 40 distinct outputs |

**THE EXPANSION PRODUCES THE MAP'S ROW — 32 tiles, i.e. 32 COLUMNS.** The
window's content is byte-identical to one of the nametable's **rows** (measured:
0 of 32 differ, at `$6000` against the nametable's row 0), and `$EDBA` expands
**16 shape indices into 32 tile bytes**. **⇒ ONE CALL CAN COVER A WHOLE
MARGIN'S WIDTH.** The margin at 21:9 is 135 pixels; one call produces 256.

**AND THE SHAPE OF THE WHOLE THING IS NOW KNOWN:**

```
the margin's column C (beyond the camera)
  -> set the game's camera variables for C
  -> call $EB91 in an isolated scope
  -> read 32 tile indices out of the $6000 window
  -> render them with the map's CHR bank and palette
  -> the isolated scope ends and the machine is restored bit for bit
```

**⇒ THIS IS RCRNESS'S ARCHITECTURE WITH A BETTER SOURCE.** RCR fills its world
cache by decoding the room out of the ROM; this fills it by asking the game's
own expansion, which is the same art by construction. The world cache is
indexed by absolute world position (§22.6), the native picture still owns the
centre, and the gate is still the pixel-for-pixel comparison against the
machine.

**WHAT IS STILL MISSING, NAMED PRECISELY:**

1. **The position → (screen, column, row) mapping** in the game's own units:
   which bits of `$31` are the screen, how `$34`'s pixels relate to the map's
   columns, and what `$36`'s units are. The sweep found *which* variables
   matter; it did not yet find the *formula*.
2. **The CHR bank and the palette** the expansion's tiles need. The routine
   selects the CHR bank itself (`LDA #$0A / JSR $C418` at `$EBEA`) — and the
   isolated scope restores the mapper, so the bank has to be read **before**
   the scope ends.
3. **Rendering the expansion's tile indices into pixels.** `src/crys_recon.c`
   already renders tiles from CHR and a palette; it would need the
   expansion's CHR window and palette rather than the frame's.

**None of the three is architecture. All three are arithmetic.**

### 22.13 The expansion's structure, and what it takes to ask for the map ahead

**THE OUTPUT IS A ROW OF 16 TWO-TILE SHAPES.** The expansion produces 32 bytes
and they come in pairs — sixteen two-tile shapes, mostly repeated pairs and `$FE` padding in the town row — and the machine's own nametable rows have the same shape. **⇒ the map is built from 16 two-tile shapes per row**, and
the expansion emits the whole row.

**THE SELECTORS, MEASURED BY SWEEPING EACH BYTE OVER ALL 256 OF ITS VALUES
AND COMPARING EVERY OUTPUT AGAINST THE FRAME LOG:**

| byte | what it selects | measured |
|---|---|---|
| **`$31`** | the map's **area** | its **high bit** switches to the other area, and the sweep's outputs were **rows the game had not drawn yet** (§22.12) |
| **`$34`** | the camera's X | **no effect**: the expansion emits all 16 shapes of the row, so which shape the camera is over does not change the row |
| **`$36`** | the map's **row** | its **high nibble** selects the area and its **low nibble** the row inside it |
| **`$66`** | the source pointer | 178 distinct outputs — it is the pointer |
| **`$67`** | the attribute accumulator | 40 distinct outputs |

**AND THE GATE, AT THE GAME'S OWN VARIABLES:** the expansion's output equals one
of the machine's own nametable rows **exactly — 32 of 32 tiles** — for every
value of `$34` and for the game's own `$31`/`$36`. **⇒ THE EXPANSION IS THE
GAME'S OWN MAP ROW, AND IT IS EXACT.**

**AND THE CALLS ARE FREE.** 4,096 isolated calls added **0.4 s** to a 34.6 s
baseline: **0.076 ms a call**. The margin needs one call per map row it shows
beyond the camera — about 28 — which is ~2 ms against a ~14 ms frame.

**⇒ SO THE FEATURE IS:** one call per map row, with `$31` set to the area the
margin wants and `$36` to the row, the 32 tile indices rendered with the map's
CHR bank and palette, and the native picture still owning the centre. **The
camera's X does not enter it at all** — the expansion emits the whole row, and
the margin's columns are the row's tiles.

**WHAT IS STILL MISSING, AND IT IS SMALLER THAN IT WAS:**

1. **The attributes.** The expansion's output is tiles; the palette comes from
   the attribute table, which the expansion writes as it goes. **So the
   attributes have to be read inside the isolated scope**, before it ends.
2. **The CHR bank.** The routine selects the bank itself (`LDA #$0A / JSR $C418`
   at `$EBEA`) and the scope restores the mapper, so the bank must be read
   inside the scope too.
3. **Rendering a tile list.** `src/crys_recon.c` renders a *nametable*; this
   is a *list of 32 tile indices*. Its tile-fetch and palette-blit code is
   already written — the input shape is what differs.

**And one thing that is NOT missing and was worth checking:** the margin's
vertical extent. The map is 30 rows and the nametable is 30 rows, so **the
whole map's height is always in the nametable** — the camera does not scroll
the map vertically at all. The margin's band is the nametable's rows, and the
expansion can be asked for each of them.

### 22.14 THE MAP AHEAD, END TO END

**Every piece of the margin's data is now measured, and it all comes out of the
game's own decoder.**

**THE DATA, ALL OF IT INSIDE THE ISOLATED SCOPE:**

| what | where | how |
|---|---|---|
| the row's **32 tile indices** | `$6000`–`$601F` | `cyc_mod_peek` |
| the row's **8 attribute bytes** | **`$6080`–`$6087`** | `cyc_mod_peek` |
| the **CHR bank** the expansion selected | in effect in the scratch | `cyc_render_chr` reads the scratch's CHR |
| the **palette** | the frame's palette RAM | `cyc_render_palette` |

**THE ATTRIBUTE BYTES WERE THE LAST PIECE, and finding them was a search over
the machine's own scratch state:** the expansion writes **nothing** to the
nametable (measured: 0 bytes) and the palette is **not** a function of the tile
(measured: **19 of 52** tiles in the town appear with more than one palette), so
the margin's palette cannot come from the tiles. Searching the scratch's zero
page and its `$6000` window for the machine's own 8 attribute bytes found them
at **`$6080`**.

**THE RENDERER.** `crys_recon_tilerow()` in `src/crys_recon.c` renders a *list of
tile indices* — the expansion's output — using the live CHR and palette and the
attribute bytes, so it works inside the scope where the expansion's own CHR bank
switch is in effect.

**THE GATE, AND IT IS EXACT.** Rendered with the machine's own attributes, the
frame's CHR and the frame's palette, the expansion's row equals **the machine's
own nametable row, 2048 of 2048 pixels**.

**AND THE PROOF OF THE MAP AHEAD.** With the camera's `$31` (`$08`) and its high
bit set — the area the camera has not reached — **240 of the 256 swept rows are
rows the game drew, with attributes that match a row the game drew**:

At `$36 = 0` the swept row is one the game drew at frames 2984..2995 (camera `$31=$08 $34=202..208 $36=147`), with attributes matching that drawn row.

**The call was at frame 2400. The game drew that row at frames 2984–2995 —
584 frames later, at a camera position the camera had not yet reached.** So the
expansion, asked for the other area, produced **exactly** the map's row and
**exactly** its attributes, before the game had been there.

**⇒ THE MARGIN'S DATA IS THE GAME'S OWN, AND IT IS AVAILABLE BEFORE THE GAME
GETS THERE.** No format to reverse-engineer, no reconstruction, and the guest is
untouched: the scope restores the machine bit for bit, and the frame log with
the calls in it is byte-identical to a run without them.

### 22.15 The wiring's shape, and the one fact still open

**THE MARGIN IS BUILT ROW BY ROW, OUT OF THE GAME'S OWN DECODER.**

For each map row the margin shows:

```
  set the game's camera variables for the map's row and the area the margin wants
  call $EB91 inside an isolated scope
  read 32 tile indices from $6000 and 8 attribute bytes from $6080
  render the row (crys_recon_tilerow) -- inside the scope, so the expansion's
    own CHR bank is in effect
  place the row's tiles at the margin's columns
  the scope ends and the machine is restored bit for bit
```

**The pieces are all measured:**

| fact | measurement |
|---|---|
| `$36` **is** the map's Y | **181 of 181 frames** of the town's walk: `($36 - map_y) & 0xFF = $00` |
| `$34` is the map's X, in pixels | `($34 - map_x) & 0xFF` is `$00` on 55 frames and `$FC` on 122 — the camera's X and the count's differ by the crop's four columns, and the two agree on the frame-to-frame movement |
| `$31` carries the map's high bits | the game's `$31` is `$08` throughout the town's walk, and the area's high bit is what the margin's other side needs |
| the row's 32 tiles | equal the machine's own nametable row, **2048 of 2048 pixels** |
| the row's 8 attribute bytes | at `$6080`, and they match a row the game drew |

**⇒ THE ONE FACT STILL OPEN IS THE COLUMN PLACEMENT: which map columns the
row's 32 tiles cover.** The row is 32 tiles = 256 pixels = **one screen's
width**, and the camera's `$34` is where the picture looks at it — which is
why `$34` does not change the expansion's output. So the row is the screen's
row, and the margin's columns are at (the screen's origin + the margin's
offset).

**AND THE GATE IS THE INSTRUMENT FOR IT, not an argument.** The expansion at
the camera's own `$31`/`$34`/`$36` already equals the machine's own nametable
row **2048 of 2048 pixels** — and that comparison is what pins the placement:
the expansion's tile *i* is the map's column (the screen's origin + *i*).
The margin's placement is then checked against the machine's own picture
wherever the two overlap, which is the gate this feature already has, in its
stronger form.

**⇒ AND THE FALLBACK QUESTION, WHICH IS NOT OPTIONAL.** The proof above is for
the **town**, whose map is two screens wide. A screen with no second screen — a
dungeon, a shop, a single-screen room — has no ahead at all, and the feature
must fall back to the strip (the map behind the camera) rather than show
nothing. **That is measurable and it is the next thing to establish**: the
expansion's area for a screen with no second screen must return the screen's
own row, and the feature must notice.

**⇒ WHAT IS LEFT, THEN, IS THE WIRING AND NOTHING ELSE:** the compositor calls
the expansion per map row, renders the row, places the tiles, and the gate
checks the result against the machine. One call per map row, 0.076 ms a call,
about 28 calls a frame.

### 22.16 The placement gate, and where it stands

**THE GATE IS THE INSTRUMENT, and it does not yet read.** The expansion's row is
the map's row for a 32-column span, and the machine's own picture is the
nametable **scrolled** — so the row cannot be placed inside the picture, it can
only be compared over the overlap, and the comparison needs the scroll's fine X
(the picture shows the nametable's column *c* at the picture's column
*c*×8 − fine, at the pixel *(c*×8 + fine) & 7 within the tile).

The gate as it stands compares the rendered row against the background capture
at every horizontal offset and every picture row, with the fine X applied, and
**the best it reaches is 10 of 2048 pixels** — noise. The comparison is wrong
somewhere, and the wrongness is in the comparison, not in the data: the same
renderer, compared against the machine's own **nametable row** rather than its
picture, agrees **2048 of 2048**.

**⇒ WHAT THE NEXT STEP IS, PRECISELY:** compare the expansion's rendered row
against the machine's own nametable row — which works — and then place the
nametable row in the picture the way the PPU places it, using the scroll's
coarse X as the nametable's origin and the fine X as the shift. The gate should
then reach 2048 of 2048 and the winning offset IS the placement, with no
argument needed. **The two things it needs and does not have yet are the
nametable's origin in map coordinates (the scroll's coarse X, less the camera's
fine X) and the row's vertical origin ($36's relation to the map's row).**

**⇒ AND THE FALLBACK IS STILL UNMEASURED:** a screen with no second screen — a
dungeon, a shop, a single-screen room — has no ahead, and the feature must
fall back to the strip rather than show nothing. The expansion's area for such
a screen must return the screen's own row, and the feature must notice.

**⇒ SO THE FEATURE IS NOT WIRED YET, and the honest summary of the state is:**
the **data** is proven end to end and safe; the **placement** is one comparison
away; the **fallback** is unmeasured. None of these is architecture any more.

---

## 23. The Disassemblies: the Map Format, the True Camera, and What §22 Got Wrong

Read 2026-12-09 from two public disassemblies (facts and addresses only; no
bytes from either are reproduced here):

- `crystalis-randomizer/crystalis-disasm` — hand-annotated, operands scrubbed,
  per-location `;; Map WxH` comments. Authoritative for layout/geometry.
- `crystalisdisassembly/crystalisdisassembly` — CDL-generated, real operand
  bytes in the fixed bank. Authoritative for instruction semantics.

Both agree on the model below. It contradicts §22.12–§22.16 in four load-bearing
places, and explains the two open symptoms (the placement gate reading 10 of
2048, and the margins corrupting on vertical scrolls).

### 23.1 The geometry: a location is a grid of 256×240 screens

- One **screen** is 16×15 metatiles (16×16 px each) = 256×240 px = 32×30 PPU
  tiles, stored as 240 raw metatile-id bytes in ROM `$00000–$0FFFF`
  (256 screens; shops are 3 more at `$14000`). **No compression anywhere in the
  map path.**
- One **location** (`$6C` `CurrentLocation`) is a `W×H` grid of screens.
  `MapData[loc]` (256 pointers at ROM `$14300`) gives five words:
  Layout, Graphics, Entrances, Exits, Flags. Layout is
  `[music, W−1, H−1, animStyle, extendedFlag, screenId…]`, copied at location
  change into RAM `$6300` at stride 8, `$80`-padded. Stored dims are
  screens−1 — verified against this ROM: Leaf (`$02`, `;; Map 2x2`) stores
  `1,1` followed by its four screen ids.
- Leaf/town is therefore **2×2 screens = 512×480 px = 64×60 PPU tiles**.
  Largest locations reach 8 wide × 12 tall (Oasis Cave–Main). Interiors are
  ordinary 1×1 locations. Shops/dungeons/towns are all the same shape.
- **CHR and palette are per LOCATION, not per screen or row.** Graphics bytes
  select the tileset (`$67`), three palette indices and the two CHR banks
  (`$7F0/$7F1`); `SelectCHRRomBanks` (entry at `$F883`) applies them per frame. The upper
  CHR bank is cycled by the animation table (`$62FE` style) — the water/torch
  animation — not by position.

### 23.2 The format is plainly in the ROM — §22.7 searched the wrong layer

§22.7 searched five shapes for the map's **expanded PPU tile bytes** and found
0 matches, concluding route A (host decode) was closed. The expanded bytes are
indeed nowhere in ROM — they are computed. But one layer down everything is
plain bytes:

```
metatile(sx,sy) = PRG[screenId*0x100 + sy*16 + sx]                 // raw ids
pattern[corner] = PRG[$10000 + tileset*0x400 + corner*0x100 + metatile]
attr2bit        = PRG[$13000 + tileset*0x40 + (metatile>>2)] >> (2*(metatile&3)) & 3
```

Tileset tables at `$10000`: metatile→pattern (12 tilesets × 4 corners × 256 B),
metatile→attribute (12 × 64 B at `$13000`), flag alternatives (12 × 32 B at
`$13E00`). **The one RAM-dependent case:** metatiles `< $20` are substituted via
the flag-alternative table when that screen's flag bit is set in `$62F0` (built
at location entry from the persistent `$64C0` bitset — sealed entrances, ice
bridges). A host decode therefore needs a RAM snapshot of
`$6C, $34–$37/$3C–$3F, $62FC–$62FF, $62F0, $6300, $67, $7F0/$7F1` — all readable
through `cyc_mod_peek` — not guest execution. The Dyna screen (`$6C=$5F`)
bypasses the system entirely and must be declined explicitly.

### 23.3 `$EB91`, `$31` and the attributes — three corrections to §22

`$EB91` is `PrepareNametableStageForVerticalScrollInternal`; `$EC87` is its
horizontal twin. Both are called from MainScroll `$E90A` when the clamped
camera crosses a tile boundary, and from the full-screen redraw `$C831` at
location change.

1. **`$31` is not an area selector.** `$30/$31` are the signed camera deltas
   from `KeepPlayerInCenterOfScreenIfPossible`, clamped to ±3 px/frame, and
   zeroed by the clamp when it fires. In `$EB91`, `LDA $31 / BMI` skips the
   `INC $37`: delta ≥ 0 (moving down) fetches the screen row **below**, delta
   < 0 fetches the **current** row. Forced redraws plant `$80` as a sentinel.
   Poking `$88` in §22 therefore selected "current row instead of next row" —
   in 2-row Leaf, the other screen row, produced before the game drew it.
   The §22.14 proof is real but misnamed, and for a 1-row location there is
   no other row: the fetch lands on `$6300` padding (screen `$80`).
2. **Attributes go to `$6100`, not `$6080`.** `WriteMetatileAttributesForVerticalScroll`
   `$EDE5` (and twin `$EE31`) read-modify-write the staging buffer at `$6100`;
   `$6080` is untouched by both routines. §22.14's "$6080" reads were not the
   expansion's attributes. This is the leading candidate for why the §22.16
   placement gate, which rendered with `$6080` bytes, only reached 10 of 2048.
3. **`$C67D` is the queue flusher, not the builder.** It flushes 8 four-byte
   descriptors at `$6200` (negative count = attribute copy from `$6100`).
   Expansion happens before it, in `MapMetatilesToPatterns` `$EDBA`. The
   `$81F0` rectangle drawer is a UI/dialog block drawer, not the map path:
   map screens are drawn by 30 iterations of the vertical streamer.

### 23.4 The true camera: `$3C–$3F`, clamped, then offset by `($3A,$3B)`

- Persistent camera is **`$3C–$3F`** (signed 16-bit pixel X/Y across the
  location); `$34–$37` is the working copy during scroll calls (and generic
  object-coordinate scratch at other times); `$02–$05` is the latched copy
  actually written to `$2005`.
- **Displayed scroll ≠ camera.** After streaming, MainScroll adds a post-clamp
  offset `($3A,$3B)`: `$3A` is a saturating integrator in [−8,+1] driven by the
  delta sign, `$3B` is +8 normally, −4 for 1-tall locations, 0 for Dyna. The
  result goes to `$02–$05`. This offset — not a literal "−2 coarse" anywhere
  in code — is the mechanism behind the fine/coarse discrepancies §20 chased
  by counting.
- **Clamps** (`ClampScreenPosition` `$EA72`), with stored dims `W−1/H−1`:
  X ∈ [−8, `(W−1)*256`], Y ∈ [0, `(H−1)*240 + 40`]. Leaf check: displayed
  scroll range measured in §19.2 was [−7, 257] = clamp range [−8, 256] plus
  the +1 end of `$3A`. **These clamps are the game's own statement of the
  bounds** — the Crystalis equivalent of the sibling's clamp argument: the
  world rectangle is `[0, W*256) × [0, H*240)`, and the clamp overshoots
  (X−8, Y+40) deliberately display padding screen `$80`, which a widescreen
  feature must clip to backdrop, never show.
- Y is **modulo 240 per screen**: the displacement adders skip `$F0–$FF`
  (`CMP #$F0` / `ADC #$0F`), so `$36` never holds 240–255 and `$37` increments
  at the screen boundary. There is no 240-px vertical cylinder of world; there
  are up to 12 stacked screens. **This falsifies §20.8's model and the strip's
  modulo-240 row indexing** (`s_map_y %= 240` in `crys_ws.c`), which wraps
  different screen rows onto the same strip rows — the direct cause of the
  margins corrupting on vertical scrolls.

### 23.5 Streaming, the split, and the status bar — now fully explained

- Streaming triggers once per tile crossing per axis (`(old^new)&$F8` on the
  clamped camera). The horizontal streamer queues a 30-tile column, the
  vertical a 32-tile row, at most one queue entry per NMI. A streamed row
  spans current+neighbour screen (`$20/$21`); the `$6300` grid supplies both.
- There are **no screen transitions inside a location** — the camera pans
  continuously across the grid. Whole-screen redraws happen only at location
  changes (exits matched at `$EB09`; types in `$6D` top bits: normal, `$20`
  seamless — coords preserved, grid+NCS swap in place — warp, pit).
- The mid-frame split is two MMC3 IRQ handlers (`$F455` wrap, `$F488` status)
  dispatched via `$F443`. The wrap handler resets `v`'s vertical part to
  NT row 0 mid-frame (armed only when `scrollYLo > 52`); the status handler
  sets `v=$2B00` (NT `$2800` row 24). Both bypass `$2005` state via direct
  `$2006` writes — which is precisely why `cyc_render_line_scroll_y()` is
  polluted by the page bit below the split (§4.11.1, §20.8): the accessor
  reports live `v`, and the IRQ rewrites it. The bands are not mysterious;
  they are these two writes at known latches (~188/190).

### 23.6 The corrected design: decode the location, clip to its rectangle

```
world = decode($6C, $6300/$62F0 snapshot)   // metatile ids -> pattern ids + attr bits, per location
camX  = ($35<<8)|$34 clamped;  camY = $37*240 + $36
shown = (camX + $3A, camY + $3B)            // == $02/$04 low bytes + screen his
margin pixel = world[shown + canvasOffset] if inside [0,W*256)x[0,H*240), else backdrop
centre       = native picture verbatim
```

- Cache decoded **pattern indices + attribute bits** per location (max
  8×12 screens ≈ 92k pattern tiles — trivial), re-render pixels per frame
  from the frame's captured CHR/palette so the animated upper bank stays
  live in the margins. Rebuild only when `$6C` or `$62F0` changes.
  (As shipped in §23.8: pattern planes come from the build-time CHR cache
  with the location's own banks applied, not a per-frame capture refresh
  — see the ninth fix there.)
- ROM access without guest calls: read the MapData/layout/screen/tileset
  banks through `cyc_mod_peek` inside an isolated scope after calling the
  game's own bank-switch helpers (`$C40E` family), which restores the mapper
  bit-for-bit. (`cyc_mod_prg_data_rw` is NOT used: it disables native
  dispatch.) A read-only PRG accessor would be the cleaner upstream patch;
  the scope route works today with zero engine change.
- 1×1 locations need no fallback special case: the clip **is** the fallback.
  Margins outside the rectangle are backdrop; the padding screen is never
  decoded or shown. Decline (backdrop margins) for extended-flag/shop
  locations and Dyna until measured.
- **Gate, stronger form:** render the decoded world at the displayed scroll
  and compare against `cyc_render_background()` over the playfield (all
  bands except status/left-fill). Near-zero disagreements or the margins go
  backdrop that frame; the centre is native regardless.

### 23.7 What must be measured before any C is written

1. **DONE — clamp/camera dump** (`tools/ws_camera_state.py`, frame logs of
   `crys_town_right`, `crys_town_left`, and a headless replay of the town
   walk; 3,400/3,400/4,200 frames). Displayed − clamped == `$3A` (X) and
   `$3B` (Y) **exactly on every settled Leaf frame** — 862/862, 862/862 and
   1,877/1,877 (Y) — the only exceptions being the 24 transition frames per
   entry (17 fade frames with dims still zero, 7 entrance frames before
   `$3A/$3B` initialise). Leaf clamps measured: camX ∈ [−8, 256], camY ∈
   [0, 280] — the disassembly values to the pixel. `$3A`∈[−8,+1], `$3B`=+8 in
   play. `$62FC/$62FD` read (1,1) in Leaf, confirming stored dims are
   screens−1. **At a frame-end snapshot `$34–$37` is scratch, not the camera**
   (equals `$3C–$3F` on 3 of 1,901 frames) — host code must read `$3C–$3F`.
   (§22.10's "`$34` is the map's X" was snapshot-point dependent.)
2. **DONE — offline decoder** (`tools/ws_decode_check.py`, ROM file +
   frame-log NT): Leaf decodes with **no guest execution**; tileset formula
   `($67&$3C)>>2` verified (ts 1), corner order TL,TR,BL,BR verified (778 vs
   661/960 for the next permutation; interleaved metatile-major storage
   scores 7.7% and is ruled out). On picture-visible rows the decoded
   pattern tiles equal the machine's NT **672/672 and 576/576 (100%)** at
   frames 2631/2671, and attributes **672/672**. Every NT mismatch lies in
   stale memory cells outside the shown window (the entry redraw sweep
   walks upward from the entrance and has not reached them) — host decode
   is exact wherever the machine has drawn, and ahead of it elsewhere.
   Animation does not change tile ids in visible rows (it is CHR-bank
   pixel cycling), so a decoded margin cannot go stale the way the strip did.
   **Whole-run sweep** (`tools/ws_decode_sweep.py`, formula placement, every
   4th settled frame): Leaf via a save-state + direction-hold cover run —
   tiles **99.367%** over all NT cells, **99.976%** over the 24-row playfield
   window (128 transient cells of 529k); Leaf via the human-played town walk
   replayed headless — **98.097%** playfield-window, worst sampled frame
   48/768 (6.25%). Every mismatch cluster is a streamer transient: NT cells
   the entry sweep or the 1-entry-per-NMI queue have not yet rewritten for
   this camera (verified by tracking fixed world tiles over time: values are
   stable before/after a camera move rewrites them, and the decoded value is
   the one that persists). Coverage in that sweep: shown tile origin x∈[−1,32],
   y∈[1,36] — the full Leaf map including both clamps. **⇒ The decode is
   exact; the NT is the thing that lags. A gate comparing decode against the
   machine must tolerate ≤ ~6% transient cells (wrong-decode signatures are
   ≥19%: wrong tileset alone mismatches 182/960).**
3. **PARTIAL — flag alternatives.** Leaf shows 76 visible tiles from
   metatiles `< $20`, all matching without substitution (their `$62F0` bits
   are clear). No recorded vector reaches a sealed cave (the playthrough
   visits locations 0/1/2 only), so the substitution path itself still
   needs a played cave capture. Design must snapshot `$62F0` and apply the
   alternative table; treat locations with any set flag bit as
   gate-checked, not trusted blind.
4. **MOOT for the decode design** (`$6100` vs `$6080`): the disassembly puts
   attribute staging at `$6100`. Only revisit if the guest-call route is
   ever revived; §22.14's `$6080` claim should be treated as unverified.
5. **PARTIAL — CHR banks.** Leaf's Graphics bytes read chr banks `$0C/$00`
   from the record; the pixel render path itself is already proven by the
   reconstruction (0.31%, §19.4). Per-location pattern-id → CHR offset
   mapping gets exercised by the implementation gate, location by location.

**⇒ THE FEATURE IS AN ARCHITECTURE AGAIN — but now a small, measured one.**
Route A (§22.5) is open; the format is plain bytes; the camera is absolute;
the bounds are the game's clamps; and the fallback is a clip rectangle.
§22.12–§22.16's guest-call wiring, the `$31` "area" model, the `$6080`
attributes and the counted-position strip are superseded by this section.
Items 1–2 above have now landed (measured 2026-12-09): the camera is
absolute at `$3C–$3F` plus `($3A,$3B)`, and the format decodes exactly.
`AGENTS.md`'s §20-derived rules (count never read; modulo-240 vertical;
`$31` as area) are therefore due for correction to §23's model.

### 23.8 Implemented: the decode compositor, and its verification

`src/crys_ws.c` now implements §23.6 (replacing the §20 strip):

- Per frame at frame-end: snapshot `$6C`, the `$07D8–$07DB` latch (the scroll
  the just-drawn picture used — **not** `$02–$05`, which by then usually
  holds the next frame's scroll: measured 141 of 869 Leaf frames still
  lagging in `$07D8`), and the `$62F0` flag bytes. Rebuild the location
  cache when location or flags change: ROM reads (MapData `$8300` table,
  layout/graphics, tileset corners/attributes/alternatives, screen blocks)
  inside one isolated scope via the game's `$C40E` bank helper, then
  flag-substitution and pattern/attribute grid construction host-side.
  Declined: extended-flag (shop) locations, Dyna `$5F`.
- Gate: decoded tiles+attributes vs the frame's captured NT over the
  24-row playfield window at the displayed scroll; declines above 15%
  mismatched cells (young locations paint through the entry sweep —
  see the fifth fix below, which superseded the age term and the
  original 10% threshold).
- Compositor: margins are decoded pixels at `shown + offset`, plain
  `shownY + y` (the within-screen modulo and west +8 correction below were
  both removed by later fixes in this section), clipped to the location
  rectangle; rendered from the build-time CHR cache with the frame's
  captured palette. Centre remains the caller's native copy.

**Measured on the shipped build** (town_right walk, 3,400 frames; town
walk replay, 4,200 frames):

| check | result |
|---|---|
| frame log, feature on vs off | **byte-identical** (three pairs of runs, incl. after fixes) |
| native coverage / cycles | 100.0% / 29,780·frame⁻¹ both runs |
| gate, settled Leaf frames | **846/846 ok**; typical 8/768 bad, worst 60/768 (7.8%) |
| presented centre vs stock crop | **55,056/55,056 px exact** at f2600/2800/3000/3200 (town_right) and f2400–3600 incl. UP/DOWN holds (town walk) |
| 1×1 / pre-Leaf presented frames | margins pure backdrop (0.0% art) |
| vertical holds | margins full both sides during UP/DOWN (f2900: west 82%, east 64%) |

Two implementation traps worth recording: the MapData pointer table is at
file `$14300` = CPU `$8300` in bank 5 (reading `$8000` reads shop-screen
data — zeros — and the build silently produces garbage locations); and
layout screen-ids must be read while bank 5 is still mapped, before any
bank switch (they are bank-5 addresses). Both were found by the gate
reading ~99% bad, which is what the gate is for.

**A THIRD BUG, FOUND FROM A WINDOWED CAPTURE (2026-12-09).** The compositor
computed world Y as `hi*240 + ((lo+y) % 240)` — modulo within the current
screen. When the picture's rows cross a screen boundary the world continues
into the NEXT screen (the NT is cyclic; the streamer writes the entering
row into NT row 0), so the formula repeated the current screen's top rows
in the picture's upper rows: on every vertical move past `lo+y >= 240` the
margins reverted to bottom-of-town art, and only looked right again in
camera lanes where `lo` was small. The gate could not see it (it compares
NT cells, whose cyclic assignment the formula matched). Fixed to plain
`shownY + y`, clipped to the rectangle. The same capture showed the
40-frame location-age gate term delaying correct margins after a state
load (whose NT is complete); the term is removed — entry redraws decline
on mismatch fraction by themselves (measured: 24 declined Leaf frames on
the town walk = 17 fade frames with no cells + entry-sweep frames at
88–100% mismatch; 862/886 ok). Centre pixel-exactness and frame-log
byte-identity re-verified after the fix; margins verified continuous at
vertical-move frames (town walk f2900/f3100) by eye and by seam metrics.

**A FOURTH BUG, SAME CAPTURE SERIES: the map-line test excluded the
post-wrap band.** `crys_ws_is_map_line` required the accessor's scroll X to
equal line 0's. Below the IRQ wrap seam the handler has zeroed v's page
bit, so the accessor reports sx differing by 256 (257 vs 1 on town frames)
— but the pages alias, and the content is the same world continuation
(§23.5). The exclusion was carried over from the strip, where it cost only
coverage; with decode it left whole bands of margin backdrop whenever
`scrollYLo > 52`, toggling as the seam swept through the playfield on
vertical moves (lower-left margin flickering at f3627→3647, margins
dropping at f3927/f4037/f4217 in the capture; upper-left-only margins on
organic town entry at f2657, filling in as vertical movement brought
`lo ≤ 52` and disarmed the wrap). The gate could not see it either (it
compares NT cells by world tile, band-blind). **Fix: every playfield row
(`y < 192`) is a map line; the status band stays excluded.** Verified:
town-walk presented frames change only in the previously-excluded bands
(west rows 44–187 at f2400, 90–187 at f3200; centre unchanged everywhere);
gate declines on that walk are exactly the 24 fade/entry frames
(1,876/1,901 ok); a save-state load shows full margins 7 frames in.
**Lesson, again: an accessor's page bit is not a world statement.**

**A FIFTH BUG, SAME CAPTURE (play3): the pannable latch and the entry
gate.** After an F9 state load into a stationary camera, the left margin
stayed backdrop for 40+ frames (measured west-margin art 0.5% at load+9,
0.0% at +19..+39, vs 58% on organic re-entry): `crys_ws_paint` required
`crys_ws_pannable()`, which only latches after a ±16px scroll drift — a
loaded stationary camera never drifts. And at location exits/entries
(north out of Leaf, north back in) the margins flickered off: the gate
declined the ~24 entry-sweep frames (NT mid-sweep, mismatch to 100%) and
single settled frames at 10.03% against the 10% threshold. Fixes:
pannability no longer gates (decode+clip+gate subsume it — title screens
still decline on mismatch at age ≥40, measured 1,943/1,983 loc-0 frames
declined); young locations paint through the sweep (decode is final art,
faded via the captured palette); threshold 10% → 15% (wrong-decode
signatures are ≥19% at best alignment, far more at formula alignment).
After: Leaf declines **0/1,901** on the town walk; entry transition is
black-frame → full picture with margins; margins present from the first
frame after a headless state load. Frame-log byte-identity re-verified.

**A SIXTH BUG, FOUND NEXT CAPTURE: painting through transitions drew
garbage.** The young-location exception paints the new location's decode
from the moment `$6C` flips — but the flip happens at the exit trigger,
*before* fade-out, while `$62FC/$62FD` dims, `$7F0/$7F1` CHR banks and the
`$07D8` latch still belong to the old location until `ChangeLocation`
runs. New tiles through old CHR banks at the old scroll read as repeated
padding-screen textures in the margins at full brightness (capture
f2692 leaving Leaf; speckled corners f2802 re-entering). Two-part fix:
**(a)** the cache flip is gated on the machine's `$62FC/$62FD` matching
the new layout — until `ChangeLocation` loads them, the previous
location's cache keeps painting (the centre is still that location,
fading); **(b)** margin pattern planes are rendered inside an isolated
scope after calling the game's own `SelectCHRRomBanks` (entry at
`$F883`), so the
patterns always come through the current location's banks ($7F0/$7F1 are
loaded by `ChangeLocation` before the sweep), while the palette stays on
the frame capture so margins fade with the centre. Verified on the
organic Leaf entry (town_right f2520 old location fading with correct
margins → f2540 black → f2550 new location faded in sync, correct art →
f2570 full): no garbage frames, Leaf gate declines still 0/1,901,
frame log byte-identical with the scoped compositor active.

> **CORRECTION (same day, later capture): the scoped-CHR half of that fix
> was itself wrong and has been removed.** A diagnostic comparing scoped
> reads against the frame capture (8.7M differing pattern bytes in a
> windowed run) showed the isolated-scope bank application never lands:
> probe bytes at `$0FC0` are identical before/after the call in both
> hosts, and read bank 14/15 data where the ROM's correct mapping
> (1K bank 1 via reg1, `$7F1=0`) and the frame capture agree (FF/00).
> The live mapping at present time holds the status-band leftover banks
> (the HUD handler switches CHR mid-frame; the next NMI restores), and
> `$F883`'s writes inside a scope do not change the `chr_off` table
> `cyc_render_chr` reads. Margins rendered through that path used
> wrong-bank patterns for some tiles (a door tile reading as wall at
> the margin/stripe boundary — the reported half-door). **Margins now
> render pattern planes from the frame capture only** (line-0 capture,
> after the game's own NMI bank application — correct in steady state
> and, with the dims-gated flip, through transitions). Temporal margin
> residuals in per-frame present runs are zero in both hosts after the
> change. (Entry-point note, verified against the annotated
> disassembly: `SelectCHRRomBanks` is entered at `$F883`; `$F893` is a
> mid-routine store. Earlier drafts of this section said `$F893`.)

**A SEVENTH FIX, FROM THE SAME CAPTURE SERIES: the left-fill stripe.**
Native columns 0–7 are the PPU's left-fill fetch; during horizontal
scrolls they show the entering NT column mid-stream and flicker
colours (bright red bars reported; visible in stock 4:3 too). In the
wide canvas they sat between the west margin and the art, duplicating
the margin's last eight decoded columns with flickering native ones
(measured headless: up to 85% of stripe pixels disagreeing with the
decode on pan frames, median 234/1776). Modernized in the widescreen
path only: the compositor paints the decoded world over native cols
0–7 (`wx = shownX + off`, no +8 correction, no duplicated seam
columns) and the caller copies only native cols 8–255. Centre
presented[135:383] remains pixel-exact vs stock[8:256]; at the worst
flicker frame the margin|stripe seam drops 66.1 → 0.0 and 85% of
stripe pixels change (exactly the flicker population). Declined
frames keep the stock fill stripe.

**EIGHTH FIX, FROM THE NEXT CAPTURE: the entering-edge art columns.**
The same streamer lag shows at the first/last ART columns (native
8–15 leftward, 248–255 rightward): the entering NT column is written a
frame late, so the edge column flashes the previous cycle's tiles
(roof/ground colours swapping) for 1–2 frames per tile crossing —
visible in stock 4:3 too. Fixed inside the widescreen mod as the
`redraw_edges` option (default on; `CRYS_REDRAW_EDGES=off` /
`CRYS_MODS=widescreen` with the option off): the gate comparison flags
each edge column separately when its decoded tiles disagree with the
NT, and only then is that edge painted from the decode — the centre
stays bit-exact machine pixels on every non-transient frame. Measured
(A/B present-out, per-frame): leftward pan diffs appear on 102/301
frames, left edge only (right edge 0), status band and centre 0;
rightward pan symmetric (right edge dominates, left near-quiet).
Unconditional painting was measured first and rejected: it changed
edge pixels on 294/301 pan frames (mostly status-band leakage, since
fixed) — conditional is the clean form. Frame log byte-identical.

> **REVISED (same day): unconditional won.** The conditional form's
> gate detection misses cases the picture shows (learn-time NT capture
> vs fetch timing), and the user-visible artifact is precisely those
> missed edge pixels being eaten on pan frames. The shipped form now
> paints both edge bands (16px each side) from the decode whenever
> `redraw_edges` is on and the gate accepts the frame — no per-frame
> detection. Steady-state decode is pixel-identical to native there
> (measured: centre/status diffs zero; edge diffs confined to the
> bands on pan frames), so unconditional painting changes only
> transient pixels. Per-edge dirty flags are still computed for
> diagnostics but no longer gate the paint ranges. (Superseded in
> part by the ninth fix below: per-column gate flags now gate the
> lag repaint; the unconditional edge bands remain.)

**Refinement, same capture: the repainted width is two tile columns.**
The first cut repainted one column (8px) and split a door/roof across
the boundary: the lag is not only tile ids — the game's attribute
staging (`$6100`/`$EE31`) also lags, sustained for ~10 frames at a
stationary camera on some slots (measured: metatile `$5B` NT quadrant
attr 1 vs tileset-table 0 at world tile (19,20), picture indices
15/25 proving the machine rendered with the stale quadrant). Painting
one column decode-correct next to native stale-quadrant pixels seams
exactly there (half a door the wrong colour). The dirty edge now
repaints a full attribute-byte width (16px: native cols 8–23 left,
240–255 right), so no seam can form inside a palette quadrant;
measured at the worst frame (town_right f2765) the native split
(green-yellow | red at col 143) becomes uniform. Diffs vs redraw-off
stay confined to the edge bands on dirty frames only.

**NINTH FIX: repaint is per tile column, gate-detected; three protections.**
The fixed two-column bands cannot cover diagonal movement: the streamer
flushes one queue entry per NMI, so the NT lags several columns deep
(measured headless on the recorded vector + slot state: a whole
house absent from the NT for ~4 frames while its columns were still
queued; the independent ROM-decode predictor showed it present). The
gate now marks every tile column whose NT tile or attribute disagrees
with the decode (`s_col_dirty[32]`) and those columns are
decode-painted however deep they run; the unconditional two-column
edge repaint remains under `redraw_edges` for the sustained
attribute-staging lag above. Three measured defects of the
unconditional form were fixed along the way, each found by the
steady-state test the earlier text claimed but had not run at a
stationary camera:

- *Sprite erasure.* Band repaint painted background over sprites in
  cols 8–23 / 240–255 every frame (~200 px/frame at a stationary
  camera). The compositor now builds a sprite-coverage mask from the
  frame's OAM (`cyc_render_oam`) and frame CHR, and masked pixels
  keep the machine's composite (`crys_ws_keep_native`).
- *Outside the rectangle.* Over native cols the compositor painted
  backdrop where the world pixel fell outside `[0,W*256)x[0,H*240)`,
  replacing the machine's cyclic-NT art (col 255 differed on 187 rows
  at a stationary camera). Native cols outside the rectangle now keep
  the machine's pixels; backdrop remains only in margins/stripe.
- *The last map row.* Stock renders picture row 191 (tile `$37` row 7
  measured: green) from status-band CHR banks — the scanline IRQ
  switches banks a line early (bank 13 tile `$37` row 7 is v=0;
  location bank 12 is v=1, orange). The decode cannot reproduce that
  row from location banks, so the last map row is never repainted.

Pattern planes come solely from the build-time capture with the
location's own banks applied. A per-frame refresh from the frame
capture (line 0) was tried and removed the same day: at some scroll
phases the line-0 capture holds wrong banks (mid-frame split), and
copying it in ate the door tile for f2617–2627 in a live windowed
session while the margin west of the seam stayed correct — the
build cache was fine there. (Frame bytes for door tile `$15` happen
to equal the cache on the phases probed first; the
live capture proved that does not hold across the whole crossing.)
With the refresh removed: stationary centre diffs remain 0/300
frames, the crossing door is formed at every frame headless and in
windowed replay, and the frame log stays byte-identical.

> **CORRECTION (same day, live capture): the door eating was the
> overscan crop's hole, not the refresh.** The presented picture was
> deleting canvas cols 73–80 (native cols 0–7) — eight columns of
> *decoded world* (the stripe paint) — because the canvas was
> allocated presented+8 for the crop to take the native fill columns
> out of its middle. That deletion is a moving 8px slice of world at
> the seam: a door crossing it lost its middle progressively (formed
> west of the hole, eaten inside it, formed east of it), and the
> window/wall art east of the hole butted directly against the art
> west of it, reading as an offset. Measured on the recorded vector +
> slot: door formed at f2609 (hole east of it), smallest at f2613
> (hole through it), full at f2642 (hole west of it). Fix: with a
> wide aspect chosen, the presented picture keeps cols 0–7
> (`l = 0` in `crys_present`, on gate-declined frames too so the
> width never flips) and the canvas is the presented width, not
> presented+8. The refresh removal above stands on its own
> measurement but was not this bug; the sprite mask and per-column
> repaint are likewise unaffected. Verified after the fix: door
> formed at every frame f2600–2650 headless and in windowed replay,
> redraw-off margins painted (the margin paint no longer depends on
> the redraw flag), steady centre still 0/300 frames, frame log
> byte-identical.
>
> **The following seam (f2590) was SDL scaling, not the latch.**
> One door line distorted for one frame as the camera carried it
> across a fixed screen column (x≈197 of a 393px window showing a
> 394px picture). The session's own wslog shows shownX perfectly
> regular through that frame (205→203→201, bad flat), and headless
> presentation at the same shownX is clean — the latch-race theory
> this paragraph first carried does not survive that log. The cause:
> `IntegerScale = 0` in the capture config forced fractional
> stretching, and the engine falls back to fractional fit whenever
> the drawable is smaller than the texture (393 < 394 here: window
> manager sizing). Center-aligned nearest sampling of 394→393 drops
> exactly one source column (196), so art crossing that screen
> column shears by 1px for a few frames — a seam that follows the
> *content* through a fixed screen position. Fix: `IntegerScale = 1`
> in `play_record.sh`'s pinned config (exact integer scaling
> whenever the window fits the texture; `CRYS_SCALE=2` makes it fit
> regardless of WM rounding). Verified: scale-2 windowed replay has
> zero shear frames by consecutive-frame shift measurement; scale-1
> xvfb shots stay exact 394×222. The latch fallback in
> `crys_ws_learn` (previous working copy when the latch disagrees
> with the 299/299 invariant) is retained as a guard — identity
> whenever the invariant holds — but it was not this bug.

**Status-band margins (later addition).** The status rows (y ≥ 192) now
paint the decoded world beside the status bar (`wy = shownY + y`, clipped
to the rectangle) instead of backdrop, so the HUD sits in a continuing
landscape. Native cols in the status band stay the machine's own (the
host copy already forced that); the paint is margin+stripe only. Canvas
rows 224–225 stay solid black in the margins: the `ws_*` tools read the
presented frame's second-from-bottom-left pixel as their backdrop
reference, and it must stay the same colour as every other
outside-rectangle area. Outside the rectangle everywhere (margins,
stripe, gate-declined frames) is solid black, not palette entry 0 —
entry 0 is per-location (green in town, brown elsewhere), so backdrop
colour there read as a coloured frame edge. Verified: predictor agrees
everywhere except the ty37 sprite row, anchor pixel is solid black,
windowed replay shows the world beside the status bar.

**Margin sprites (later addition).** Actors are drawn into the margins from
read-only captures at `DrawMetasprite`'s per-part loop tops (`$8331`
normal, `$8380` mirrored; bank `$0E` at `$8000` — the sibling project's
hook-before-the-cull design, transplanted). The game computes each part's
16-bit screen X (`$12` + signed dx; callers pre-cull whole objects, the
per-part ROR/EOR test at `$8337` handles edge parts) and throws away
whatever falls outside [0,255]. The hooks (content-keyed sites in
`game.toml`, callbacks return 0) capture part quad + object screen pos +
working scroll per part, freeze the world anchor at emission, and the
compositor paints a snapshot of keyed persistent records taken at the
previous learn plus any part first captured this learn (emission
during frame F builds the OAM drawn in F+1, and objects emit on their
own cadence, so per-frame lists flicker them in and out of the margins
— measured on a live capture (earlier capture): an NPC present one frame, gone
the next; corrected in the live-capture re-run below — a previous-only paint
made a newly emitting NPC (the green girl, first captured at F401 as
the camera panned left into her) appear one frame late, and sprite
pixels landed in the machine-visible native columns; records keyed by (object,
sub-draw, part offset) — object
pinned by an entry hook at `$8268` — persist across emission gaps
(age-pruned after 8 frames), and records sharing (object, part offset)
from different sub-draws are deduped at paint by capture stamp (the sub
counter flips when the second-metasprite path runs on some frames only;
painting both doubled actors at two anchors' distance — measured on a live capture:
slight double, then black gaps, then gone). Anchor math is exact per
branch (normal: `$12 + dx`; mirrored: `$12 - 1 - dx - 8` — measured
against live OAM over 5,126 matched parts, zero error on both branches,
after an earlier shared-bias version read a constant −1 on all 487
delta votes). Parts the machine painted are overwritten by the native
copy afterwards, so no ownership test is needed; behind-background parts
clip against the decoded background. Verified: town NPC in the west
margin and straddling the seam as one continuous figure, present on
every frame of the crossing, anchor error zero on all matched parts
(headless + windowed), frame log byte-identical (hooks are read-only),
centre unchanged. Object-specific emitters outside `DrawMetasprite`
(projectiles, HUD pieces in other banks) are not captured.

> **CORRECTION (live-capture re-run, same capture series): paint timing and
> the viewport clip.** Two defects in the paragraph above, both
> reproduced headless from the capture's own load-state + vector
> (wslog identical frame-for-frame) and fixed: (1) **spawn latency** —
> a previous-snapshot-only paint shows a newly emitting object one
> frame late (the green girl in the far upper-left margin, first
> captured at F401 as the camera panned left into her: absent from
> the F401 picture, present at F402). Existing parts keep their
> previous-frame values (pose consistency with the machine's copy);
> parts with no previous (object, offset) record paint immediately.
> (2) **Inside the machine-visible columns** — sprite pixels landed
> in native cols 8–255, where the machine owns the picture. Margin
> sprites now paint in the margins and the revealed stripe
> (cols 0–7, the PPUMASK-clipped band stock shows as backdrop),
> never in cols 8–255, at every aspect; visibility is a function of
> canvas width alone (16:9/21:9/32:9 verified). **First cut of this
> fix clipped cols 0–255 and was wrong**: cols 0–7 became a dead
> zone (machine clips them, margin skipped them) that a straddling
> character vanished into for the crossing — measured on the live capture
> re-run: appearing, half black (dark decode tiles showing where
> her stripe half belonged), less visible, then whole at cols ≥8.
> Stripe completion (the sibling model's band rule) closes it:
> continuous from margin through stripe to the machine's own cols.
> Measured after the fix over the full live capture and live-capture replays:
> sprite-off A/B differs by **0 pixels in cols 8–255** on every
> frame (thousands of sprite pixels in margin+stripe); frame log
> mod-on vs mod-off byte-identical; windowed replay shows her
> continuous from the emission frame.
>
> **CORRECTION 2 (live capture, same series): never-emitted objects are
> synthesised from their records.** The woman in red at world
> x~240 is inside the wide canvas from entry (shown_x 257) but the
> game does not emit her — zero captures, zero OAM entries — until
> the pan brings her into activation range ~157 frames later, so
> emission capture alone cannot show her at entry no matter the
> paint timing. The compositor now also synthesises parts for
> objects with no captured record this location: metasprite quads
> decoded from ROM by replicating `DrawMetasprite`'s selection
> arithmetic (table by id bit 7 after the `$360` direction add,
> version from `$4E0` step, pattern adjust `$320` + bit5 `$40`,
> mirrored flip set, second metasprite via `$580`), placed from
> the live record world position (`$70/$90`, `$B0/$D0`) every
> learn — the sibling model's record-driven placement. Verified
> quad-for-quad against her first emission (table 1, version 0,
> all six parts), continuous in the margin from entry through
> the captured handoff, 0 sprite pixels in cols 8–255 on both
> live capture and recorded vectors, frame log byte-identical (the decode
> runs in an isolated scope).
>
> **CORRECTION 3 (live capture): the caller's Y borrow.** Placement from
> the world record alone put synthesised objects 16px low whenever
> `recYlo < shownylo`, jumping at the captured handoff (measured
> live capture: the red woman's feet at y124 → y108 between the synth and
> captured frames). Measured over 1,390 emissions: the caller's
> screen-Y derivation drops an extra 16 exactly in the low-byte
> borrow cases (711/711), never otherwise, and X has no such
> quirk. Synthesis replicates it (`wy = recY + dy - 16` on borrow);
> her hair-top/bottom are constant across the handoff after the
> fix (y89/108, frames 2570–2585). The borrow must be evaluated
> against the **working** scroll bytes ($04/$05 at learn — what
> the next emission's caller will subtract), not the latch: with
> the latch the toggle lands frames early/late while the camera
> moves in Y, and synthesised objects jump 16px at each crossing
> (measured on a live capture: wolf up at 3311, down at 3405). With the
> working bytes the synth toggle coincides with the game's own.
> The dialog discriminator itself went through two forms: changed
> cells only (/dialog eaten from its second frame on, when its
> cells stopped changing), then mismatch-age (flapped: UI cells
> reset their age and became repaintable again in cycles). Final
> form is stateless: a mismatch is streamer-late only if its NT
> tile equals the decode tile one screen-width behind/ahead (the
> previous occupant of the slot); dialog tiles match nowhere and
> decline the frame outright. Dialog boxes verified intact on
> the recorded vector replay (full width, all lines, from the
> opening frame through 60+ frames); every-10th-frame seam scan
> of that replay clean (median seam-discontinuity ratio 1.21).
>
> **CORRECTION 5 (live capture dialog, measured against mod-off): the
> dialog is bank-switched content.** The box sits in the same NT
> tiles (gate bad stays ~14/768 — tile indices match the decode);
> the game switches CHR banks for its band, so band repaint with
> location-bank patterns eats the box edges while the tile gate
> sees nothing. Paint-time exemption: a pixel whose NT tile
> matches the decode but whose rendered colour differs from the
> frame's own background capture is bank-switched content and is
> never repainted (keep_native likewise). Dialog centre diff vs
> stock: 2,155px → 0. The changed-cell/stale classification alone
> was insufficient because the dialog never changes NT tiles at
> all after opening.
>
> **CORRECTION 6 (live capture seam regression): pattern-value test.**
> The pixel-diff exemption also exempted attribute-lag pixels
> (tile matches, palette quadrant stale): v equal, colour differs
> — exactly the cells edge-band repaint exists to fix, and the
> miscoloured seam returned at the west edge (frame 3178).
> Refined: exempt only when the pattern *values* differ across
> the tile row (bank-switched pattern), or when the divergence
> persists past attribute lag's flush window (per-slot age > 12;
> dialog solid-fill rows whose patterns coincide still exempt
> after ~12 frames). Dialog centre diff vs stock after refinement:
> 109px, all in the top leftover band (y0–9, pre-existing);
> attr-lag repaint verified active in band columns. Paint dedupe
> also keyed by sub-draw (live capture: a slime's right part eaten frame
> by frame -- second-metasprite parts share part offsets at a
> different anchor, and newest-stamp dedupe across subs dropped
> the first metasprite's part). UI marks
> persist while the cell keeps mismatching (dialog cells are
> marked from their opening frame and stay marked; a mark clears
> on match or when the cell becomes stale-classified), and the
> paint skip applies only in native cols >= 8 -- an earlier
> staging/flag write on an exiting tile otherwise black-barred
> the west margin (frame 2816, tile (32,16)). Final form:
> per-tile-row verdict (pattern values mismatch across the row,
> or >=1 value mismatch with >=6 colour diffs for solid fills)
> plus per-slot persistence age > 12 for coincident-pattern rows;
> a page-flip test was tried and removed (it fired on natural
> wrap-seam lines, not dialog). Dialog centre diff vs stock on
> the recorded vector: 109px (top leftover band only) by +29
> frames, ~220px in the first 1–2 opening frames.
>
> **CORRECTION 7 (live capture margin flicker): gate on UI cells only.**
> The 15% total-mismatch threshold flashed the margins off
> during diagonal pans (streamer lag spikes to 15.4% measured).
> The settled gate now counts only UI-classified cells (changed
> or non-stale mismatches): streamer-late cells are already
> classified and excluded, dialog/UI still declines at >32, and
> a wrong decode still mismatches as UI everywhere. Replay of
> the recorded vector: zero black-margin frames in 1,402.
>
> **CORRECTION 8 (live capture: top entering row + sprite-paint survival).**
> Three transient artefacts, each reproduced headless mod-on vs
> mod-off on the capture's own vector. (a) **Top bar**: after a
> 240px screen-boundary crossing the top tile row renders from
> status-band CHR banks for ~3 frames (white/blue bar at canvas
> y0-3, live capture 3077-3079; in stock replay too, 806 white px at the
> worst frame) while the gate sees bad=4/768 because the NT tiles
> match -- the bank-switch exemption preserved the contamination.
> The top gate row now repaints like the side bands (redraw_edges)
> with the bank exemption bypassed there; steady state is unchanged
> (decode==native). The first art column is NOT exempted
> (dialog box left border sits at off 12-15; exempting rel1 repainted
> decode over it, dialog diff 109 -> 662px on the live-capture replay --
> tried and reverted). (b) **Sprite paint in clean centre columns
> was erased by the host's native copy** (the copy overwrote every
> non-dirty tile column unconditionally), so a culled part in
> rel3-29 flashed with the dirty-column cadence (live capture: eyeball
> parts visible only on frames 2901/2905/2909). The compositor now
> records painted pixels (s_spr_painted) and the host copy preserves
> them unless keep_native wins (machine sprite / UI / bank content)
> -- parts show continuously (eyeball template hits 63 consecutive
> replay frames, was 0). Dialog intact (159px centre diff, 108 of
> it the known top-band residual); frame logs byte-identical.
>
> **CORRECTION 9 (live capture: supersession, synth centre, latch scoring).**
> (a) **Stale animation parts**: records persisted across re-emissions,
> so a previous animation's not-re-emitted part painted alongside the
> new one (player sub0 sword/arm through animation B, frames
> 2622-2627, until age-out). At learn, an object that captured
> anything this frame (age==1) drops its older records -- concurrent
> sub-draws captured the same frame survive together, cadence gaps
> (nothing captured) keep everything. Arm-region centre diff on the
> live-capture replay: baseline noise only (was the floating hand). (b)
> **Synthesised parts paint only outside native cols 8-255** (margins
> + stripe): inside the viewport the machine is authoritative, and
> never-emitted records there include inactive spawn slots -- six
> static eyeball records (ids 235/236) around town (198,77) etc.,
> dead centre of the native picture at shown (129,31), never emitted
> in 2,302 replay frames, previously painted over the roof once
> sprite paint survived the host copy. Centre eyeball template
> match now 0; margin synthesis (red woman, wolves) unchanged. (c)
> **Latch pick scored by pixel agreement**: the value rules cannot
> separate a torn latch within 4px of prev from a torn stored-prev
> (live capture's 1px margin vs f2900/f3058 every sprite doubled
> for one frame plus the stripe shear -- both live-only, absent
> headless). Candidates (rule pick, prev working, raw latch) are
> scored decode-vs-background over the playfield window; a clear
> winner (>total/7) overrides the rule pick, ties keep it. Dialog
> centre diff back to the 109px baseline; frame logs identical.
>
> **CORRECTION 10 (live capture: synth candidacy by $340; dialog solid-fill).**
> (a) The blanket synth-centre restriction of CORRECTION 9 cut a
> legit never-emitted NPC in half at off256 as she crossed into the
> native picture (live capture: skin-cluster bbox pinned at the boundary,
> occluded westward -- not the status bar). Record dumps over two
> full replays give a clean active/inactive discriminator: synth
> candidacy now requires $340+obj != 0. Inactive slots (the static
> eyeball spawns 19-25, uninitialised garbage) read $340==00 on
> every one of 1,802 learns (with $4E0==FF and all other record
> bytes zero); every active or moving object (0,1,3,13,14,15,16,
> 17,18) reads 02/06 on every learn. The centre restriction is
> removed: the girl crosses off256 continuously (skin count
> constant in replay), eyeball template hits are 0 in centre AND
> margins (previously filled the west margin on a pan, live capture
> 3790). (b) Dialog left-edge dashes (live capture 3065): band repaint at
> rel1 painted decode over solid dialog blue on rows where the
> pattern verdict and age test had not yet engaged. bank_ui now
> also exempts a solid-fill row (background one flat colour where
> the decode row is not; attribute lag keeps the backdrop colour
> in-row so never qualifies). Rel1 dialog diff 0 across the
> replay's dialog window; frame logs identical.
>
> **CORRECTION 11 (live capture: latch scoring axes; synth gate relaxed).**
> (a) The doubling+seam-bar one-frame artefacts recur live-only
> (f2900, f2927: identical signature, +68 magenta px,
> ghost offset (+2,-3) canvas px; absent headless). The SDL loop is
> sequential (run, frame_end, show), so it is the latch pick: the
> CORRECTION 9 scoring used whole-pair candidates {rule, prev,
> latch} -- the true alignment can be (prev_x, latch_y), which no
> pair represents -- and step-8 sampling aliases on 8px-periodic
> textures. Scoring now covers all four axis combinations at step
> 3, only when candidates differ, and logs scores under
> CRYS_WS_SYN_TRACE (LATCHSCORE) for the next live occurrence.
> (b) An overworld slime popped into the east margin only at
> activation (f3871, mid-margin; margin and gate healthy
> before). The CORRECTION 10 $340==0 gate is relaxed to the
> full-empty record ($340==0 AND $4E0==FF AND $3A0/$460/$480/$4A0
> all zero -- the measured inactive-slot signature): a populated
> pre-activation record now synth-shows in the margin, true
> inactive slots stay excluded (eyeball template hits still 0
> centre and margins in replay). CAND trace lines (pre-gate,
> under CRYS_WS_SYN_TRACE) record every uncaptured candidate's
> record bytes for the next diagnosis. Frame logs identical.
>
> **CORRECTION 12 (live capture: sprite Y bias; per-object spawn latency).**
> (a) Painted sprites sat 1px above machine-drawn ones: anchors are
> OAM Y coordinates (caller stores desired_y-1; PPU draws at
> OAM_Y+1), and both capture and synth inherit the -1 -- invisible
> while mask-covered in native cols, but a 1px step at the seam on
> margin->native handoff (live-capture replay: girl skin ytop 86 in
> margin vs 87 machine, stepping exactly at off8). Paint Y is now
> anchor+1; replay ytop constant 87 across the seam. The earlier
> anchor-vs-anchor offline checks could not see this (both sides
> biased equally). (b) Ghost hair/doubled part for exactly the
> animation-switch frame (f2900, f2927, f3000:
> identical +68px, offset (+2,-3)): the per-part spawn-latency path
> painted a new-animation part (new key) at the new emission's
> anchor while the machine still showed the previous emission.
> Spawn latency is now per OBJECT (new parts paint immediately
> only if the object has no previous-snapshot parts at all);
> animation-change parts wait one frame and paint machine-aligned
> via the snapshot. Latch scoring at those frames had already
> picked correctly (5070/5120 at f601) -- not a latch fault.
> (c) Behind-BG dapple shadows (live capture 2833-2840): a green NPC
> walking behind a roof at the west seam, head front / body behind
> per-part priorities -- machine-faithful in native cols; margin
> replication uses decode bg_v. Single-tile/column one-frame BG
> flips (3510 roof tile, 4424 grass tile, 4598 seam line) do not
> reproduce headless and score correctly in LATCHSCORE; they
> remain live-only transients under diagnosis (SPR_DUMP next run).
> Frame logs identical; dialog 124px (109 baseline + Y-shift
> surface).
>
> **CORRECTION 13 (live capture: fringe suppression + paint provenance).**
> One-frame all-sprite doubling recurred (f3357/f3494) with
> latch pick exonerated again (LATCHSCORE 5072/5077 at both frames)
> and paint list exonerated (snap1-only, counts normal; anchors
> uniform per stamp in DUMP). Fringe pixels carry sprite palette
> colours, offset by exactly one emission delta -- a painted copy
> from the wrong emission time base, mechanism not yet identified
> (candidates: present composed against a neighbouring learn's
> state on catch-up frames). Defensive fix: sprite paint in native
> cols is suppressed within 2px of any machine sprite pixel (mask
> dilation), which removes any <=2px fringe copy regardless of
> source; margins/stripe unaffected, culled edge parts (off>=256)
> unaffected. PAINTLIST now logs snapshot stamp maxima + shown,
> and PAINT lines cover obj1, so the next occurrence carries full
> provenance. Girl seam Y verified constant in replay; ghost scan
> (on-magenta > off+20) empty; frame logs identical.
> Live38 follow-up: no doubling at all; one residual 1px seam
> strip on animated sand (f4361) with shown/snaps/stamps all
> verified correct in trace (PAINTLIST stamp maxima line up;
> no LATCHSCORE candidates that frame). Attributed to CHR
> animation-bank phase: the build-time cache holds one phase of
> the sand-sparkle pattern; when the live phase differs, the
> bank exemption copies native pixels in the rel1 band while the
> margin keeps cache phase -- a 1px pattern discontinuity at
> off8 for the flip frame. Cosmetic and rare; a per-tile
> frame-pattern refresh would risk the scroll-phase wrong-bank
> errors the cache exists to avoid, so it is accepted for now.
>
> **CORRECTION 4 (live capture wolves): the full Δ.** The borrow was
> only half of it: Δ = 16·($05 hi byte) + 16·borrow — the caller
> subtracts scroll as a 256-based 16-bit value (`SBC $04` / `SBC
> $05`, plus `SBC #$0F` on borrow, at `$8157`–`$8160` in bank
> `$0E`) while scroll ticks are 240-based, so each screen-row of
> vertical scroll adds 16px of anchor offset. Town objects
> (hi=0) showed only the borrow term; overworld wolves (hi=3–4)
> sit 48–64px from the naive placement, jumping at synth↔captured
> handoffs in both directions. Verified over 13,291 captured
> parts: exact for every non-player object (player off by 3 at
> deep-south scroll, pre-emission frames only). Wolves continuous
> through both former jump frames after the fix; frame log
> byte-identical; sprite-off A/B clean in cols 8–255.

Verification (recorded vector + slot, headless present-out vs stock
screenshots, `--ram-init zeros`): stationary camera, no input — **0
centre pixels differ over 300 frames** (was 72,986 before the three
protections). Diagonal crossing f2600–2699 — centre diffs confined to
rel cols 0/1/30 (10,148 / 1,041 / 1,496 px over 100 frames, the
gate-flagged lag columns); predictor-vs-presented mismatches only the
ty37 sprite row. Frame log mod-on vs mod-off byte-identical
(40,918,596 bytes over 2,700 frames). Windowed replay (Xvfb,
`win_test15`) shows the door fully formed at the crossing frame
f2636; an earlier red-cluster-width "dip" metric was an artifact —
door tile `$15` is mostly v=1 (colour `$20`), so its red part is
inherently ~3px wide in stock and presented alike.

**Tooling note (same capture series): `play_record.sh` mod selection.**
Captures were inheriting whatever the last windowed session left in
`build-cycle/mods/state.toml` (shared mutable state the window reads and
rewrites). Ported from the sibling project's `SDB_MODS`: `CRYS_MODS` is a
feature-id list (`crop-overscan`, `widescreen`; unset or empty = stock —
no mod is on unless named), generated into `state.toml` in both the
capture's private catalog and `build-cycle/mods/` before every run, with
`[feature.values] aspect` (from `CRYS_ASPECT`) directly beneath the
widescreen feature when enabled. Stock 4:3 is simply
`tools/play_record.sh <name>` with no `CRYS_MODS` at all.


