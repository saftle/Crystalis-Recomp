# Active engine patches

Patches applied to `external/nesrecomp` by `setup.sh`, in filename order. See
[`README.md`](README.md) for the rules they must satisfy.

There are **none**, and `external/nesrecomp` is pristine at its pinned revision.

**One patch was written, verified and archived** — `archived/001-frame-state-capture.patch`,
documented in [`archived/archived-patches.md`](archived/archived-patches.md) with
its revival condition. In one line: the engine's live nametable/palette/CHR
accessors return the **next** frame's state at a host callback on a frame
boundary, because a game writes them in vblank; the patch added an opt-in copy
taken at line 0 instead. It had exactly one consumer, a widescreen resolver, and
that feature was removed when the measurements showed **this cartridge has no
off-screen world to widen into**. The finding is the valuable part and it is
recorded in `docs/research.md`; the code is parked, not carried.

That is the whole lesson, written down because it nearly went the other way: the
patch was hard-won, it met every rule in `README.md`, and it was still being
defended in conversation two days after its consumer was deleted. **A patch's
justification is its consumer, not its cost.**

---

## Template

When one is added, use exactly this shape and fill every field. A patch whose
entry skips a section is a patch nobody can safely revive.

```markdown
## NNN_short-name.patch (active YYYY-MM-DD)

- **What:** one sentence. The mechanical change.
- **Why written:** what could not be done without it — AND what still uses it.
- **Blast radius:** which games change behaviour, and which do not.
- **Verified:** the measurements, with the commands that produced them and the
  numbers they returned.
- **Three traps worth recording:** the things that will be re-learned the hard
  way if they are not written down. Optional, but the highest-value field.
- **Afterlife:** what happens when upstream takes it, or rejects it.
- **Revive/drop:** the condition under which this patch becomes unnecessary.
```