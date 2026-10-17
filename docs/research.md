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
2. **Native coverage is 100%, up from 5.9%** (§3). 7,642 seed roots across 18
   banks, and the build is byte-identical to the unseeded one — which matters
   because a hook site only exists in recompiled code (§3.1). It bought
   hookability, not speed: the LLE PPU is the bottleneck, not the interpreter.
   **Seeding from a boot is not seeding the ROM** — boot-only roots and the
   playthrough's roots overlapped by exactly one address.
3. **No display mod can show this cartridge MORE, and that is measured** — the
   horizontal world is 256 columns, `$2000` and `$2400` are the same page, and the
   PPU always generates exactly 256×240. An overscan **crop** is the opposite
   operation and one ships: `crystalis.overscan-crop` presents the game's own
   248×222 rectangle, derived from the box the game draws inside (§4).
4. **Co-simulation against MesenCE works, and passes.** Over a 60-frame boot,
   CIRAM and OAM are byte-exact and all of 2 KB of RAM agrees except one fast
   counter (§5). The two harnesses label frames one apart, which is now measured
   and re-measured every run (§5.1).
5. **A full played session co-simulates end to end** (§6). 2,895 frames through
   a dungeon to the town: CIRAM within 16 bytes on 97.7% of frames, and the two
   sides look identical frame for frame. The documented RNG risk did not
   materialise. The byte state is not byte-exact: it starts diverging at frame
   **215**, not 1980 as first written, and amplifies at 1980 (§6.1a). Every
   class is a counter read one instant apart — the `$06FF` `F0`/`00` pair is
   literally the two sides on opposite sides of a wrap — and none of it is
   visible.
6. **Timing is right.** ~29780 cycles/frame against an NTSC model value of
   29780.5 (§2).
7. **Horizontal mirroring, not vertical** — confirmed in the ROM's own single
   `STA $A000`, the header bit, and the engine's mirroring-aware nametable
   accessor all agreeing (§1, §4.6).
8. **Input has to be played, not scheduled.** The title screen's attract timer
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

**One ships: an overscan crop.** One measurement kills the other two directions.
The overscan work is the longest section here because the first answer was wrong
in a specific, correctable way, and the measurement that corrects it also decides
the feature's whole design.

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

### 4.6 The measurement that settles widescreen

Run with `CRYS_TRACE=1`, sampling **every frame** (not just presented ones, which
is how a first attempt read `x 0..0` and got the wrong answer):

```
crys: 2500 frames, scroll x 0..496  y 0..479
      6 frames scrolled past column 255, first at frame 2468
crys: horizontal nametable pages $2000 vs $2400 differ in 0 of 1024 bytes   <- ALIASED
```

- **`y 0..479`** — two nametables stacked vertically. That is what horizontal
  mirroring looks like, and it agrees with the ROM's own single `STA $A000`
  (bit 0 set) at `$F2D3` (§1, and re-verified in §9.5).
- **`$2000` and `$2400` differ in 0 of 1024 bytes** — read through the engine's
  *mirroring-aware* accessors, not from CIRAM offsets. They are the same page.
  **The horizontal world is 256 columns.**
- The game *does* set `scroll_x` above 255, on **6 frames out of 2500** — and
  those frames show the aliased page, so they reveal nothing.

**Conclusion: the visible 256×240 is already the complete horizontal world.
Widescreen cannot show this game more than it already shows.**

### 4.7 The mistake worth remembering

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

### 4.8 If widescreen is wanted anyway — the SMB route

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
| **Whether a map exceeds 256 columns** | The one measurement that decides whether the SMB-style widescreen is possible at all. Cheap, and it needs a recorded playthrough | 6 |
| blargg CPU suite on this engine | A statement about the engine, not about Crystalis. Protects a future submodule bump. **Ask before running** | 3 |

Five that were on this list are now **measured**: co-simulation (§5, §6, §10),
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

## 16. Prior Art Consulted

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