# Crystalis Recomp

> **Early.** The cycle backend builds, boots and runs the stock ROM on accurate
> timing. Nothing beyond that is claimed yet — see
> [`docs/plan.md`](../docs/plan.md) for what is actually verified and what is
> still open.

## Engine patches

**One active**: [`001-frame-state-capture.patch`](001-frame-state-capture.patch),
documented in [`active-patches.md`](active-patches.md). It adds an opt-in copy of
the nametable, palette and pattern window as the frame **drew** them, because the
live accessors return the *next* frame's state at a host callback on a frame
boundary — a game writes them in vblank, and no callback sits inside that gap.
77 insertions, 0 deletions, verified inert.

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

## Reviving an archived patch

Move the file from `patches/archived/` to `patches/` and it will be applied on
the next `setup.sh`. Re-read its `Revive if:` line first — it records the
condition under which it was worth keeping, and that condition may have changed
in both directions. Then update both markdown files, because the
revival/archive status is duplicated there and a stale one will mislead the next
reader.
