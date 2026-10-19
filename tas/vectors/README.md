# Input vectors

| vector | what it is |
|---|---|
| `crys_boot.input` | a diagnostic probe, not a playthrough: it presses START on the title screen and nothing else |
| `crys_playthrough.input` | **the real thing** — 2,895 recorded frames from power-on through the story intro, the cave, a shop, a save, a death and a restart. Recorded with `--record-input`. `docs/research.md` §6 is not reproducible without it |
| `crys_town_right.input` | `crys_playthrough.input` + `2750 RIGHT`: the playthrough then walks right until the camera stops, which is how the town's 499-column extent was measured (research §4.7) |
| `crys_town_left.input` | the same with `2750 LEFT`, which walks the camera the other way and finds the far end of the map |

The two town vectors are **derived, not played**: each is the playthrough file
with one line appended, so the game state up to frame 2750 is identical to the
playthrough and only the last few hundred frames differ. They exist because a
boot cannot answer the world-extent question — no map on the boot path pans — and
because the answer has to be reproducible from a clean clone, which rules out
keeping the file in `tmp/`.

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