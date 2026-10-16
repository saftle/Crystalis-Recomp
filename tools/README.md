# tools

**Small by choice.** Harnesses get ported when something needs them, not in bulk
— porting a tool nobody runs produces untested code that looks tested.

`docs/plan.md` is the authority on what is needed and in what order. The short
version:

| Priority | Tool | Why |
|---|---|---|
| **Done** | `play_record.sh` | Play in a window, record the session as a replayable `--input` vector |
| First | `tools/tas/` | Co-simulation against MesenCE. The accuracy gate. Game-agnostic apart from a ROM path and a hash — port `run_tas.py`, `diff_tas.py`, `mesen_tas.lua` and the converters |
| First | `tools/frame_gen/run_frames.sh` | MesenCE reference frames. Its sandbox recipe encodes three traps (see below) |
| First | `tools/dis65.py` | Dependency-free 6502 disassembler. Needed the moment an address has to be confirmed rather than assumed |
| Later | `tools/compare_frames.py` | Palette-index frame comparison. Informational only |
| Later | `tools/blargg/` | Engine gate on a submodule bump. **Ask before running it** |
| Last | anything game-specific | Nothing is known about this cart's quirks yet. Derive them from the ROM, not from the sibling project's findings |

## play_record.sh

Because sometimes the gate you need is a human holding a controller. Hand-written
vectors fail here for reasons nobody can read off the code — **Crystalis's title
screen sits on an attract timer** and ignores input pressed outside a ~250-frame
window, and three hand-written attempts to reach gameplay all missed it.

**`CRYS_TRACE=1` also prints the game's scroll range**, which runs with no mod
enabled and is the measurement that decides whether any "show more of this game"
feature can mean anything here (`docs/research.md` §4.3).

```bash
tools/play_record.sh playthrough
```

Plays in a window and leaves a replayable vector, a `CRYS_TRACE=1` log and
screenshots in `tmp/playthrough/`. Close the window when you have what you came
for — the vector records the true frame count, but only if you close it normally
rather than `SIGKILL`ing it.

**Runs until you close it by default.** How long it takes to reach the part you
want is not knowable in advance, and a capped run that stops short is worse than
a long one. `tools/play_record.sh playthrough 3000` alone no longer caps anything;
pass `CRYS_UNLIMITED=0` for the cap back.

| | |
|---|---|
| `CRYS_SHOT_EVERY` | **present** every N frames, not a screenshot interval |
| `CRYS_SCALE` · `CRYS_FRAMES` · `CRYS_UNLIMITED` | window scale · frame cap · run until closed (**default on**) |
| `CRYS_LAUNCHER` · `CRYS_UNCAPPED` | keep the launcher · run as fast as the machine can |

Two traps baked into the script:

- **`WindowScale` is pinned** in a derived `config.ini`, or the screenshots make
  the game run in slow motion — the readback cost scales with the renderer's
  pixel count, not the file size, and the pacing loop then drops the run to ~2/3
  speed with the audio. `Player1Source` is deliberately **not** touched: player 1
  is the keyboard and player 2 the controller, so a config that loses that
  records the whole session on port 2.
- **There is no mod catalog here yet**, so the script runs stock. When a package
  lands it must copy `build-cycle/mods` per run: `state.toml` is shared mutable
  state, and two concurrent runs can leave a feature `enabled = false`, making
  the whole run silently stock. One `nes_game` per mods directory.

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