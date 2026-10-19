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