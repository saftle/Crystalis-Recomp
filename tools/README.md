# tools

**Mostly empty by choice.** Harnesses get ported when something needs them, not
in bulk — porting a tool nobody runs produces untested code that looks tested.

`docs/plan.md` is the authority on what is needed and in what order. The short
version:

| Priority | Tool | Why |
|---|---|---|
| First | `tools/tas/` | Co-simulation against MesenCE. The accuracy gate. Game-agnostic apart from a ROM path and a hash — port `run_tas.py`, `diff_tas.py`, `mesen_tas.lua` and the converters |
| First | `tools/frame_gen/run_frames.sh` | MesenCE reference frames. Its sandbox recipe encodes three traps (see below) |
| First | `tools/dis65.py` | Dependency-free 6502 disassembler. Needed the moment an address has to be confirmed rather than assumed |
| Later | `tools/compare_frames.py` | Palette-index frame comparison. Informational only |
| Later | `tools/blargg/` | Engine gate on a submodule bump. **Ask before running it** |
| Last | anything game-specific | Nothing is known about this cart's quirks yet. Derive them from the ROM, not from the sibling project's findings |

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

- **System `python3` (Pillow + numpy) for image work; `venv/bin/python3` for
  `nesasm` only.** Never mix them. The venv's pip is broken, so any dependency
  declared in `pyproject.toml` may genuinely not be there — prefer
  dependency-free.
- **Every third-party addition records provenance at add time** (who made it,
  under what licence, and how redistribution is avoided). Code goes in
  `NOTICE.md`; test data goes in the nearest README. Not as later cleanup.
- **A tool that has never been tested against a known positive has not been
  tested.** Prove it can see the effect before trusting a negative from it. Three
  instruments in the sibling project passed over zero examined frames and read as
  clean.
- Scripts that back a `docs/research.md` claim live **here**, never in `tmp/`.
  `tmp/` is scratch; anything a reproduction depends on is not.