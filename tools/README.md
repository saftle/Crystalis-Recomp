# tools

**Small by choice.** Harnesses get ported when something needs them, not in bulk
— porting a tool nobody runs produces untested code that looks tested.

`docs/plan.md` is the authority on what is needed and in what order. The short
version:

| Priority | Tool | Why |
|---|---|---|
| **Done** | `play_record.sh` | Play in a window, record the session as a replayable `--input` vector **and pin the machine with a save state** |
| **Done** | `tools/state/` | Takes save states out of a running window, and asks whether a replay loaded from one came back to the same machine |
| **Done** | `tools/tas/` | Co-simulation against MesenCE. The accuracy gate. Game-agnostic apart from a ROM path and a hash — `run_tas.py`, `diff_tas.py`, `mesen_tas.lua` and the converters |
| **Done** | `tools/frame_gen/run_frames.sh` | MesenCE reference frames. Its sandbox recipe encodes three traps (see below) |
| **Done** | `tools/dis65.py` | Dependency-free 6502 disassembler. Needed the moment an address has to be confirmed rather than assumed |
| Later | `tools/compare_frames.py` | Palette-index frame comparison. Informational only |
| Later | `tools/blargg/` | Engine gate on a submodule bump. **Ask before running it** |
| Last | anything game-specific | Derive game-specific findings from the ROM. `tools/widescreen/` in the sibling project is a different cartridge's analysis and would need rewriting, not copying |

## dis65.py

```bash
python3 tools/dis65.py "roms/Crystalis (USA, Europe).nes" F45B 12 $((16 + 0x3C000 + 0xF45B - 0xC000))
# args: ROM file, hex CPU addr, instruction count, file offset of that address
```

Official opcodes only, linear sweep, no resync after data bytes. Copied from the
sibling project unchanged — it is cartridge-agnostic (ROM file, address, count,
file offset) and dependency-free on purpose, so a broken venv can never stop
someone confirming an address.

**The file offset is the whole trap**, and the same one is documented in
`AGENTS.md`: for a banked PRG ROM it is

```
offset = 16 + (bank4k * 0x1000) + (cpu_addr - 0x8000)
```

where `bank4k` is the 4 KB bank *as currently mapped*. MMC3 puts R6 at `$8000`
and R7 at `$C000` with the last bank fixed, so the fixed bank's addresses are
`16 + 0x3C000 + (addr - 0xC000)` — that is the `$F45B` form above — and anything
in the switchable slot is ambiguous until you have read the register writes that
selected it.

**Verified here against a known positive:** `$F45B` disassembles as the MMC3 IRQ
handler's mid-frame `$2006`/`$2005` sequence documented in
`docs/research.md` §9.2, and `$D430` is the scene-setup code it also quotes.

**Two traps that produce plausible output rather than an error** (research §4.12):
the payload is **256 KB PRG and then 128 KB CHR**, so `len(rom) − 16` as the PRG
size puts every offset 128 KB out and the fixed bank sweeps as `FF FF FC E4 …`;
PRG ends at `16 + 0x40000`. And **a linear sweep of the fixed bank finds no
nametable writes at all** — all 32 `STA $2007` in `$E000`–`$FFFF` are the palette
blitter at `$F8D0`, and the map writer is in **bank 30**, which MMC3 maps into
`$C000`. Scan all 32 banks by `STA $2007` density before concluding anything.

## world_camera.py

The 2D version of the above, and the one that found the town's camera actually
moves continuously in both axes while `world_extent.py` (1D, horizontal) is the
one that proved it does not have world outside its viewport. It exists because
the first version of this test failed three different ways before it was
trustworthy, and each failure is recorded in the docstring:

1. SSD normalised by overlap area — a mean error over a quarter of the picture
   beats a mean error over all of it, so every search ran to its boundary with
   "100% agreement". It agreed because it was comparing six pixels.
2. A template cut from the top-left makes leftward pans unreachable by
   construction.
3. A missing `cx0` in the offset arithmetic added 75 px of bias per step, which
   a chain accumulates without limit and which read as a 1,647-column world.

The self-test is the check that matters: **a frame compared against itself must
return exactly (0, 0)**. It is the cheapest possible proof the index arithmetic is
right, and it is what caught all three.

**A fourth one, found when the docstring above was checked rather than trusted.**
The scale detection read `s = w // 256 if w % 256 == 0 else 1`, and its docstring
gave a *fictional* failure ("a CRYS_SCALE=2 capture is 504x462" — measured, it is
512x480, which the rule handles correctly). The invented failure mode is what let
the real one sit there: **every size this project presents that is not a multiple
of 256 fell through to 1x** — the 248 crop, and the 394 / 518 / 790 widescreen
widths. Right by luck at 1x, silently wrong by 2× on the same capture at
`CRYS_SCALE=2`. The native size is now **looked up in a table of the sizes this
project can present, and an unrecognised one refuses** rather than guessing;
`--scale` is the override.

Modes:

```bash
# a single frame against a reference
venv/bin/python3 tools/world_camera.py ref.png moving.png

# a whole walk: frame-to-frame, accumulated
venv/bin/python3 tools/world_camera.py --chain --csv out.csv tmp/x/w_*.png
```

`--chain` is the mode that produces a camera walk. It needs a known positive and
a known negative before it is believed: a clean (0,0) self-test and a NO-MATCH
on an unrelated frame. Both are in the tool's own header.

## screen_identity.py

The instrument that decides whether a neighbouring-screen preview is buildable, and
the one that **refuted two of this project's own measurements** on the way. Read it
before designing anything that has to tell one screen from another.

```bash
venv/bin/python3 tools/screen_identity.py tas/runs/play2/cyc/frames.bin
venv/bin/python3 tools/screen_identity.py tas/runs/play2/cyc/frames.bin --pic --lo 2400 --hi 3900
```

It answers two questions about a `--frame-log`:

1. **Does a screen come back with different graphics?** If yes, a cached neighbour is
   stale on the second visit.
2. **How long does a screen cut take?** If more than a frame, a snapshot lands
   mid-transition.

**CIRAM, not the picture, is the default signal** — 2 KB a frame against 120 KB, so
a 14,434-frame run is 29 MB instead of 1.8 GB — and it ignores sprites, which move.
`--pic` switches to the picture when the question is about rendering.

Three things it found, all of them refusals:

- **The picture never repeats.** Median lifetime **1 frame**, 924 distinct pictures in
  14,434 frames. An exact fingerprint is useless on this cartridge.
- **CIRAM is no better** — 924 snapshots — because the game repaints a nametable
  column every ~8 frames even when nothing has changed (research §18.5). Both signals
  need a *tolerance*, and the tolerance is only safe at a cut, never during a pan.
- **`$6C` is not a screen id.** Research §7.5 calls it a map/scene id, which reads
  like a free screen identifier. Over the same run it takes **8 distinct values** in
  18 segments, median lifetime 338 frames — it distinguishes *areas*, and it does not
  change at a screen cut. Recorded so nobody re-derives it.

**And one number it got wrong the first time**, which is the reason to trust its
output over prose. A `≥ 40%` picture delta was read as "a screen change" from the
banded distribution. A focused town dump shows **cuts at 29.6%** and **pans sustained
at 18–36%** — the bands overlap and magnitude alone cannot separate them. What
separates them is *shape*: a cut is **one** large frame then calm, a pan is **many**.
And even that is insufficient, because a pan pauses when the player stops. **The
tool's `--pic` mode prints the per-frame table; the reasoning is in
`docs/research.md` §21.3.**

### `--cuts` — the detector that shipped

The cut test is **"a frame that no translation of the previous frame explains"**:
a camera pan is a pure translation of the nametable, a cut replaces the content.
Search +-4 px on both axes, take the best residual, and a cut is one that still
leaves **15%** differing.

It is **scored against known frames** every run, and it is validated live: the
shipping build (`src/crys_ws.c`) finds **the same 239 frames** this tool does
over a 14,434-frame playthrough, in two languages, apart from a uniform +1
frame-numbering offset.

**Three corrections came out of building the feature, and all three were found by
looking at pictures rather than by reasoning:**

- **A fade is not a screen.** 30 of the 239 cuts have a picture with <=3 distinct
  colours. A flat picture carries no identity -- two different dark rooms are
  within a few percent of each other -- and it is not a room.
- **Cuts come in bursts.** The gap between consecutive cuts is 112 cuts at <=5
  frames and **zero at 6**. The town entry is four cuts three frames apart and only
  the last is a screen; the first three are the wipe, and caching one puts a blend
  of two rooms in the margin.
- **The direction is the first cut of the burst's.** The player is walking when a
  transition *begins*; the game swallows the input for its duration.

`--cuts --residual N` prints the residual histogram, so the threshold is justified
by the distribution rather than picked out of it.

## ws_*.py — the widescreen instruments

Seven instruments for the map margins, and **two of them measured the wrong
thing until this was written down.** They all read the *presented* picture —
`--present-out` writes what the window would show, crop and margins included —
so two things about that picture have to be right before any of them mean
anything.

**THE PICTURE IS 248 COLUMNS WIDE, NOT 256.** The presented picture carries the
crop, and the crop takes the native picture's own eight left fill columns out of
the **middle** of a wide canvas. So the native block starts at
`(width - 248) // 2` — 135 at 21:9, 73 at 16:9, 271 at 32:9. The old figure,
`(width - 256) // 2 + 8`, is **four columns too far right**, which cuts the
margin short; and `ws_strip.py` had it **a whole tile** out.

**THE BACKDROP IS THE BOTTOM-LEFT PIXEL.** The backdrop is the game's palette
entry 0, and the compositor fills the margin's status-bar band with it — so
**the bottom-left pixel of the presented frame is always the backdrop**. The
obvious reference, the pixel at `(2, 2)`, is in the **west margin**, and the
moment the margin has any art in it that pixel becomes an art colour and every
backdrop column in the east margin reads as art. A tool that reports the east
margin as full of art on a frame where it is empty looks exactly like a tool
that measured something.

| tool | what it answers |
|---|---|
| `ws_frames.py` | Where the picture is, where the map's art reaches, and how much of each margin has any in it — frame by frame, over a whole walk |
| `ws_margins.py` | Whether a margin **mirrors** the picture (the same map column twice) and whether it is empty |
| `ws_overlap.py` | Whether two frames' columns that name the same map column show the same art — the margin's **provenance** |
| `ws_region.py` | The same, for one chosen span of columns, with the worst column named |
| `ws_strip.py` | The same map column from two frames, side by side and magnified |
| `ws_seam.py` | Whether the seam between the margin and the picture is an outlier among the picture's own column boundaries |
| `ws_placement.py` | Where the map column really is, from two frames of the same static screen |
| `ws_agree.py` | The margin against the centre, over a whole run |
| `ws_map_rom.py` | Whether the map's tile data is in the ROM as plain bytes — **it is not**, in any of five shapes (research §22.7) |
| `ws_expand_oracle.py` | Whether a call to the game's own map expansion produced a map row the game had **not drawn yet** — the map ahead (research §22.12) |
| `ws_true_camera.py` | The true camera from a `--frame-log-at mesen` log: `$3C–$3F` clamped camera vs latched shown scroll vs `$3A/$3B` offsets, at lags −1/0/+1 (research §23.7, from `tmp/ws-fix/measure1.py`) |
| `ws_present_check.py` | Presented-frame checks for the decode compositor: centre pixel-exact vs stock, margin art coverage, seam vs interior column diffs (research §23.8 verification tables; generalised from `tmp/ws-fix/decode_check.py`) |

**`ws_frames.py` and `ws_margins.py` also had a row/column transposition**, and
it was invisible: `art[0:pic0]` is a run of **rows**, not the margin's columns,
so the "west margin" count was the picture's top rows and the "east margin"
count was **always zero** — the east slice ran past the bottom of the image.
Both now index `art[:, a:b]`.

**The rule these four mistakes make:** an instrument's reference has to be
checked against the thing it is meant to reference. The geometry was four
columns out, the backdrop was a pixel in the wrong place, the margins were
rows, and every one of them produced a number that read as a measurement.

## world_extent.py

The one test that answers "does this game have world outside its viewport", and it
needs no archaeology:

```bash
venv/bin/python3 tools/world_extent.py before.png after.png [--label "..."]
```

Takes two screenshots of the *same* panning map at two camera positions, searches
every **signed** shift, and prints the best one. A clean peak at a shift equal to the
camera delta means the picture is the nametable shifted — so the map is whatever the
nametable holds and the camera is panning across it. No peak means something is
being rewritten as the camera moves, so the nametable is a window into a wider map.

**Search signed shifts.** The one-sided version of this search reads as "no peak, so
the world is wider", which is how a 499-column claim survived review here: the peak
is at **+40** and the camera moved **−40**. Swapping the two arguments moves the peak
to −40, which is how the tool proves it is seeing an effect and not a coincidence.

It crops to the game's drawn rectangle (248×222) first, because an uncropped frame
carries eight columns of PPU left-column fill and leftover tiling that do not shift
with the camera, and a constant error floor a real peak has to clear.

Measurements and both corrections: `docs/research.md` §4.7, §4.8 mistake 3.

## attr_layout.py

Scores candidate background-attribute layouts against the machine's own picture:

```bash
venv/bin/python3 tools/attr_layout.py probe.bin bg.png [--rows 4:192] [--from-x 8]
```

The attribute table's address is not a variable — on a 30-row page it is rows 30-31,
page offset 0x3C0, by construction. What a cartridge varies is how many tiles one
byte covers (1, 2, 4 or 8) and how its two bits split into four quadrants
(row-major, the textbook, or column-major). This scores all eight against the
capture.

**Run it against a frame the resolver already reproduces first.** On the boot it
separates the candidates cleanly — 0.00% for one byte per 4×4 tiles quadrant
row-major, against 1.66%, 10.76% and 16.19% for the alternatives. **A tool that has
never seen a positive cannot distinguish "no layout works" from "the tool is
broken",** and this one was broken twice before it was validated: once by recovering
a palette slot (slots share colours, so a pixel gets relabelled and every candidate
scores wrong), and once by sorting candidates into rank order by label rather than
by score.

`PROBE.bin` comes from the host extras' `CRYS_WS_PROBE`, which runs **inside** the
`CRYS_WS_DUMP` block so the nametable, the per-line scroll table and the palette RAM
all come from the same frame as the capture. That is not tidiness — the scroll table
and the palette both move every frame, and a probe from a different frame compares
two different games.

Used to settle the attribute layout for this cartridge (textbook, and only because
of the boot control). Findings: `docs/research.md` §4.11.1.

## play_record.sh

Because sometimes the gate you need is a human holding a controller. Hand-written
vectors fail here for reasons nobody can read off the code — **Crystalis's title
screen sits on an attract timer** and ignores input pressed outside a ~250-frame
window, and three hand-written attempts to reach gameplay all missed it.

**A vector records the inputs, not the run** — and Crystalis rolls its dungeons and
loot from an RNG in RAM. So a capture also pins the machine with a **save state**.
`tools/state/` (below) is what takes it.

**`CRYS_TRACE=1` also prints the game's scroll range**, which runs with no mod
enabled and is the measurement that decides whether any "show more of this game"
feature can mean anything here (`docs/research.md` §4.3).

```bash
tools/play_record.sh playthrough
```

Plays in a window and leaves a replayable vector, a `CRYS_TRACE=1` log,
screenshots, **a save state** and a private copy of the mod catalog in
`tmp/playthrough/`. Close the window when you have what you came for — the vector
records the true frame count, but only if you close it normally rather than
`SIGKILL`ing it.

**Runs until you close it by default.** How long it takes to reach the part you
want is not knowable in advance, and a capped run that stops short is worse than
a long one. `tools/play_record.sh playthrough 3000` alone no longer caps anything;
pass `CRYS_UNLIMITED=0` for the cap back.

| | |
|---|---|
| `CRYS_SHOT_EVERY` | **present** every N frames, not a screenshot interval |
| `CRYS_SCALE` · `CRYS_FRAMES` · `CRYS_UNLIMITED` | window scale · frame cap · run until closed (**default on**) |
| `CRYS_LAUNCHER` · `CRYS_UNCAPPED` | keep the launcher · run as fast as the machine can |
| `CRYS_ANCHOR` · `CRYS_ANCHOR_PROBE` · `CRYS_ANCHOR_PORT` | frame to pin the machine at (**default 2400**, `0` disables) · frames later to pin a second state, so the anchor can be *checked* rather than merely taken · port |
| `CRYS_VECTOR` | replay a recorded `--input` **through the window**, unattended |
| `CRYS_TCP` | the window's debug server. **One client at a time** |
| `CRYS_EXTRA` | any other flags — and they reach every printed replay command |
| `CRYS_MODS` | which mods are on: a feature-id list (`crop-overscan`, `widescreen`), **generated** into `state.toml` per run (below). Unset or empty is **stock** — native 256 presentation; no mod is on unless named |
| `CRYS_ASPECT` | widescreen aspect when enabled: `stock` \| `16:9` \| `21:9` \| `32:9` (default `16:9`) |
| `CRYS_REDRAW_EDGES` | `on`\|`off`: repaint the flickering entering-edge art columns from the decode (default `on`) |
| `CRYS_LOAD_STATE` | save state to load in the window at start (over TCP — `--load-state` forces headless), so a capture begins mid-game. Vector stamps are shifted by the state's frame counter so the printed replay reproduces |

**The mod selection is generated, not inherited.** The window reads
`build-cycle/mods/state.toml` beside the executable — shared mutable state
that the last session (launcher, in-game menu, or an older capture) left
behind — so a capture used to run with whatever mods the previous session
happened to select, and nothing in the run said so. `CRYS_MODS` (the sibling
project's `SDB_MODS`, ported 2026-12-09) makes the selection the script's:
it writes a fresh `state.toml` (enabled flags from the list, `[feature.values]
aspect` directly beneath the widescreen feature when on) into the capture's
private `mods/` **and** into `build-cycle/mods/` before the run, and prints
`mods on: ...` at the top. The window rewrites the shared file on exit; the
next run overwrites it again. A typo in `CRYS_MODS` fails before launch with
the valid list. **Unset means stock**: no capture runs a mod unless the
command names it.

```bash
# stock 4:3, native columns (incl. the left-fill stripe), no wide canvas
# (this is also the default -- no mod is on unless named):
CRYS_SHOT_EVERY=10 CRYS_ANCHOR=0 ./tools/play_record.sh stock43
# the 248x222 crop only:
CRYS_MODS=crop-overscan ./tools/play_record.sh cropped
# widescreen at 21:9:
CRYS_MODS=widescreen CRYS_ASPECT=21:9 ./tools/play_record.sh wide219
```

Traps baked into the script, each of which cost something:

- **`WindowScale` is pinned, and the config is written from scratch.** Or the
  screenshots make the game run in slow motion — the readback cost scales with the
  renderer's pixel count, not the file size, and the pacing loop then drops the run
  to ~2/3 speed with the audio. It used to `sed` three keys out of
  `build-cycle/config.ini` and inherit everything else, which made a capture a
  function of a file the launcher and the in-game menu both rewrite;
  `HdPackEnabled = 1` was sitting in there, unpinned, altering captured images.
  `Player1Source` needs no entry at all — `cyc_bindings_default` already sets
  `source[0] = 1`, so that trap is closed by construction.
- **There is no `VSync` key** at this engine pin: `grep -rn VSync runner/cyc/`
  matches only SDL2's own headers. The old `sed` line for it never matched a key,
  so it pinned nothing while looking as though it had.
- **The replay command needs `--mods-root`, always.** The window reads
  `build-cycle/mods` with no flag to redirect it; the headless host reads nothing
  without one. So the script snapshots the catalog per run — `state.toml` is
  shared mutable state, and two concurrent runs can otherwise leave a feature
  `enabled = false`, making the whole run silently stock. One `nes_game` per mods
  directory, and the replay points at the capture's own copy. Without the flag the
  state is 122 960 bytes short and the anchor gate reports `DIFFERENT SIZE` on
  every capture.
- **A flag that changes the machine must reach the replay command.** That is what
  `CRYS_EXTRA` is for. It refuses `--ram-init`: the script passes `zeros`, a
  replay has to match, and extras land last — so that override is the one way to
  make a capture silently unreproducible.
- **The frame you ask for is not the frame you get** — 3 frames late once, 5
  twice, same request, same ROM. `anchor.json` records what the server *reported*.

Full measurements: `docs/research.md` §16, and `tools/state/README.md` for the
anchor tool on its own.

## state/

Save-state anchors for `play_record.sh`, so a capture pins the **machine** and not
only the inputs. See `tools/state/README.md` for the measurements, and
`docs/research.md` §16 for the record.

## frame_gen/ — MesenCE probes

`run_frames.sh` exports reference frames. The three Lua probes alongside it are
for asking the *oracle* questions the cycle backend cannot be asked, and all
three take `OUT` and write a file — `--testRunner` stdout carries no logs.

Run them through the sandbox in **The MesenCE sandbox** section below: the
sandbox must own the binary, `cd` in before running it, and take an **absolute**
ROM path. Copy the script into the sandbox and reference it by bare name.

| Probe | Answers |
|---|---|
| `lua_probe.lua` | What does this MesenCE build's Lua API actually call things? Dumps every enum, then tries to register one callback per candidate `(memType, range)`. **Run it before writing any other probe.** |
| `vram_trace.lua` | Does the game rewrite the nametable while the camera moves, or draw once and leave it? Logs every contiguous run of `$2007` writes with its destination. |
| `zp_watch.lua` | Which routine draws this, and what does *it* think it is drawing? Dumps PC + registers + a configurable set of zero-page variables at the moment of a `$2007` write. |

```bash
# once, to learn the API surface
xvfb-run -a ./Mesen --testRunner "$ROM" lua_probe.lua          # -> /tmp/lua_probe.txt

# does the town redraw its nametable as the camera pans?
OUT=tmp/x/vt.txt TAS_LUA=tmp/x/frames.lua MAXF=6000 \
  xvfb-run -a ./Mesen --testRunner "$ROM" vram_trace.lua

# what did the screen builder believe it was drawing, on one frame?
OUT=tmp/x/zp.txt TAS_LUA=tmp/x/frames.lua MAXF=450 TARGETF=441 MODE=row \
  xvfb-run -a ./Mesen --testRunner "$ROM" zp_watch.lua
```

`TAS_LUA` is a Lua file returning a table of per-frame button masks, MSB-first
`A=0x80 B=0x40 Select=0x20 Start=0x10 Up=0x08 Down=0x04 Left=0x02 Right=0x01`
— the same convention as `tools/tas/mesen_tas.lua`. Omit it and nothing is
pressed.

**These three earned their place by finding things, and the prober found a bug in
itself first.** `lua_probe.lua` dumped `callbackTypes: exec=2 read=0 write=1` —
**there is no `writeMemory`**, which is what `vram_trace.lua` and `zp_watch.lua`
correctly use, and what the prober itself had been passing. MesenCE accepted the
nil and defaulted it to `write`, so the probe ran, wrote a plausible file, and was
wrong. **A nil argument that happens to be accepted is worse than one that
errors**, because nothing tells you the name was invented.

**The same trap runs the other way, and it is why "the callback fired" is not
evidence the name is valid.** In `memTypes`, `nesPpuDebug=265` *is* present — and
it is the one candidate whose registration **fails**. The candidates that fire are
`ppu` and `ppuDebug`, which are **not in the enum at all**, so they are nils taking
the same fallback. **Compare against the dumped enum, not against the callback
count.** An earlier note in this file read that result the other way round and
concluded the *name* was the typo; the name was right and the probe's other three
candidates were wrong.

`zp_watch.lua` on a 60-frame boot independently located the palette blitter at PC
`$F8EF` writing `$3F00`, the routine research.md §4.10 records at `$F8D0`.

**Pin the names you use against the dump before trusting a probe that used them.**
`vram_trace.lua` and `zp_watch.lua` both use `emu.callbackType.write` (correct) and
`emu.memType.ppuDebug` (a nil that works only by the fallback above). That is
enough to produce §18.5's data and it is real data — but the second one is riding
an unspecified default, so if MesenCE ever validates that argument the probes stop
working **silently**. Replace `ppuDebug` with the dumped `nesPpuDebug` before
either is relied on again.

**`vram_trace.lua` shipped broken twice and a run proves nothing.** Its first
two versions produced runs of length 1 for every single write — `flush()` on
each `$2006` write, then a continuity test (`pending.addr == vl`) that is always
false because `vl` was already incremented past it. Both looked like working
tools, because both wrote a plausible file. Check `MINN` actually filters
something before believing a run: a log of a thousand one-byte blits is not a
finding, it is an artefact of the probe.

**`MODE=run` is the default and `MODE=row` is the one to reach for.** `row`
assumes 32-byte nametable rows, which is wrong for any game with a non-standard
tilemap; `run` logs the first write of each contiguous run, which needs no
assumption about tile geometry. `zp_watch.lua`'s default `ZP` list is
Crystalis's screen-builder working set (`$8C/$8D` destination, `$8E/$8F` source,
`$72` row width, `$73` row count, `$06FE` per-screen tile offset) — **override
`ZP` for another cartridge** rather than editing the script.

## The MesenCE sandbox, when it arrives

Three traps, all recorded because each presents as "Mesen produced nothing":

1. **MesenCE reads `settings.json` from the directory its binary sits in, not from
   `$HOME`.** Overriding `HOME` does nothing. The sandbox must own a *copy of the
   executable* plus its `settings.json`.
2. **`xvfb-run` word-splits the program path.** It execs via `sh -c`, so a path
   containing spaces — this repo's own path has one — breaks *even when quoted*.
   `cd` into the sandbox and run `./Mesen`.
3. **After `cd`, relative ROM paths stop resolving.** Pass an absolute path.

## Rules for anything added here

- **`venv/bin/python3` for everything here.** It is the one interpreter, with
  Pillow and numpy installed. System `python3` also has both, at *older* versions,
  so a script that passes under one can fail under the other — never mix them in a
  single command, and do not conclude a tool is broken before trying it under the
  venv.
- **`tools/dis65.py` stays dependency-free on purpose**, so a broken venv can
  never stop someone confirming an address.
- **Every third-party addition records provenance at add time** (who made it,
  under what licence, and how redistribution is avoided). Code goes in
  `NOTICE.md`; test data goes in the nearest README. Not as later cleanup.
- **A tool that has never been tested against a known positive has not been
  tested.** Prove it can see the effect before trusting a negative from it. Three
  instruments in the sibling project passed over zero examined frames and read as
  clean.
- Scripts that back a `docs/research.md` claim live **here**, never in `tmp/`.
  `tmp/` is scratch; anything a reproduction depends on is not.