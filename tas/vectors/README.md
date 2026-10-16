# Input vectors

**Empty.** No vector exists for this project yet.

Every artifact this project will ever verify against is an input vector, and the
first one is `docs/plan.md` item 1 — the co-simulation run that decides whether
any accuracy claim can be made.

## Format

The engine's own `--input` schedule format, so a vector is replayable directly:

```
# comment
<frame> <button names or ->
<frame> <button names or ->
```

`-` means "all released" and every button listed stays held until the next line.
Frame numbers are **video frame indices** — the index of the frame *about to
run*, which is what the scheduler matches steps against.

The canonical NES button bitmask used by every co-simulation tool (copy it into
the vector's own metadata so it is self-describing):

```
A=0x80  B=0x40  SELECT=0x20  START=0x10  UP=0x08  DOWN=0x04  LEFT=0x02  RIGHT=0x01
```

## Rules for vectors recorded here

- **A vector from a played session is a research artifact; a hand-written one is
  not.** Hand-written vectors fail in ways nobody can read off the code — an
  input window that opens late and *silently drops* presses aimed before it, or a
  bug that needs a character to walk clean across a screen edge rather than step
  over it once. Record with `--record-input` and play the game. The sibling
  project found ten of its eleven bugs that way and by no other means.
- **`--ram-init zeros` on every run that uses a vector**, or the recording is one
  sample of a random boot and the replay is a different run.
- **Note the frame count a recording actually ran.** Closing the window flushes it;
  `SIGKILL` does not.
- **Provenance in-file.** Third-party vectors (a TAS, say) keep the author's
  credit and a link — never re-host the file, and label clearly whether it is a
  parseable test vector or a real playthrough.