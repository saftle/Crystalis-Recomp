# Active engine patches

Patches applied to `external/nesrecomp` by `setup.sh`, in filename order. See
[`README.md`](README.md) for the rules they must satisfy.

There are **none**. Crystalis runs on the stock engine at its pinned revision,
which is the state worth measuring from first — a patch written before anything
is known about how the stock build behaves is a patch written against a guess.

---

## Template

When one is added, use exactly this shape and fill every field. A patch whose
entry skips a section is a patch nobody can safely revive.

```markdown
## NNN_short-name.patch (active YYYY-MM-DD)

- **What:** one sentence. The mechanical change.
- **Why written:** what could not be done without it.
- **Blast radius:** which games change behaviour, and which do not.
- **Verified:** the measurements, with the commands that produced them and the
  numbers they returned.
- **Three traps worth recording:** the things that will be re-learned the hard
  way if they are not written down. Optional, but the highest-value field.
- **Afterlife:** what happens when upstream takes it, or rejects it.
- **Revive/drop:** the condition under which this patch becomes unnecessary.
```