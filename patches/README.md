# Engine patches — Crystalis Recomp

> The cycle backend builds and runs the stock ROM with two display mods
> (`crystalis.overscan-crop`, `crystalis.widescreen`). Four engine patches
> are active locally and upstreamable as-is; see
> [`docs/plan.md`](../docs/plan.md) for what is verified and what is open.

## Engine patches

**Four active**: [`001-frame-state-capture.patch`](001-frame-state-capture.patch),
[`002-game-default-audio-synthesis.patch`](002-game-default-audio-synthesis.patch),
[`003-controller-clock-during-extra-scanlines.patch`](003-controller-clock-during-extra-scanlines.patch)
and [`004-menu-item-capacity.patch`](004-menu-item-capacity.patch),
documented in [`active-patches.md`](active-patches.md). 001 adds an opt-in copy of
the nametable, palette and pattern window as the frame **drew** them, because the
live accessors return the *next* frame's state at a host callback on a frame
boundary — a game writes them in vblank, and no callback sits inside that gap.
77 insertions, 0 deletions, verified inert. 002 lets a title declare its default
audio synthesis (zero is the engine default, legacy), seeded before `config.ini`
loads so a saved `Synthesis` key still wins — without it the window applies the
legacy default over a game's band-limited request while headless honours it.
12 insertions, 0 deletions. 003 clocks the controller ports during the extra
blank scanlines of a PPU overclock, where the audio clock is deliberately
frozen; at stock timing it is never called. 49 insertions, 0 deletions.
004 raises the runtime menu's item array from 128 to 512 rows: host rows,
then the game's own menu items, then Mods rows, then Quit / Save states /
Rewind all share that one array through a silently-refusing `add()`, so a
game declaring ~200 per-entry rows (a cheat file) silently lost the
trailing host rows, Save states included. 1 line changed.
(The archived `002-window-follows-picture` below is a
different, dormant patch with the same number in its own series.)

A patch is applied here while it is on its way upstream, and the patch file's own
header is written for the engine's maintainers, not for this project. The
project-side record is [`active-patches.md`](active-patches.md).

**One archived**: [`archived/002-window-follows-picture.patch`](archived/002-window-follows-picture.patch),
documented in [`archived/archived-patches.md`](archived/archived-patches.md). It
resizes the SDL window when the presented picture's size changes. It is dormant
because the widescreen feature stopped changing size mid-run — the fix was to ask
for a fixed width once — so the bug it fixes is unreachable rather than absent.

## The workflow

`setup.sh` applies every `patches/*.patch`, in filename order, after each
submodule checkout. The submodule therefore stays pinned to a pristine upstream
revision while a change that still needs upstreaming is usable here.

- **Active patches**: `patches/NNN_short-name.patch`, documented in
  [`active-patches.md`](active-patches.md). Applied automatically.
- **Dormant patches**: `patches/archived/NNN_short-name.patch`, documented in
  [`archived/archived-patches.md`](archived/archived-patches.md). **Not**
  applied — `setup.sh` only globs `patches/*.patch`, one level deep.

`setup.sh` skips a patch that no longer applies rather than failing, and says so
out loud. A patch that stops applying is information: either the engine grew the
feature itself, or the patch needs rebasing. Both are worth knowing.

## Rules for an active patch

1. **Strictly additive.** It may enable something the engine refused, or widen a
   capability. It must not change behaviour for a game that did not ask, because
   the engine is shared and every other recomp depends on it being a no-op for
   them.
2. **Documented at add time**, never as later cleanup: what it does, why it was
   written, its blast radius, the evidence it is safe, and what happens if
   upstream takes it. `active-patches.md` has the template.
3. **Never committed inside `external/nesrecomp`.** The submodule's working tree
   is *expected* to be dirty while a patch is applied; any other dirt is ours to
   explain.
4. **Gated on both engines' suites** before it counts as done — the game gate
   (co-simulation) and the engine gate (blargg). See AGENTS.md.
5. **On its way upstream.** A local patch is a proposal in waiting. If it lingers
   past the point where it is useful, delete it and re-implement against the
   engine.
6. **The patch file stays upstreamable.** Its header describes the change in the
   engine's terms and carries none of this project's history; the project-side
   record is `active-patches.md`.

## When an active patch lands upstream

1. Delete the patch file (the upstream commit is the durable record).
2. Bump the submodule pin past the merge commit.
3. **Diff the upstream implementation against the patch, hunk by hunk.** A
   merge that "looks like" our patch can carry a fix ours lacked — the
   sister project's 008→PR#69 is the worked example (upstream added a
   `cpu6502.h` hunk ours did not have, and it was the one that mattered).
4. Re-run the gates the patch was written for, on the upstream build
   (game gate here; blargg only if asked — see AGENTS.md rule 8).
5. Update the references in the docs (AGENTS.md and docs/).

Draft commit subjects for upstreaming follow the house style: scope +
artefact + effect, findings in the body. For 001: *"cyc_render: opt-in
capture of the frame's own nametables, palette and pattern window"*.
For 002: *"cyc host: let a title declare its default audio synthesis"*.
For 003: *"cyc apu: clock the controller ports during the extra blank scanlines"*.
For 004: *"cyc ui: raise the runtime menu's item capacity"*.

## Reviving an archived patch

Move the file from `patches/archived/` to `patches/` and it will be applied on
the next `setup.sh`. Re-read its `Revive if:` line first — it records the
condition under which it was worth keeping, and that condition may have changed
in both directions. Then update both markdown files, because the
revival/archive status is duplicated there and a stale one will mislead the next
reader.
