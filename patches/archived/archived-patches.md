# Archived patches

Patches below are **dormant**. `setup.sh` globs `patches/*.patch` one level
deep, so nothing in `archived/` is applied. The submodule stays pristine at its
pinned revision.

To revive one, move the file to `patches/` and re-read its **Revive if** line
first — that condition is what made it worth keeping, and it can change in both
directions. Then update both this file and `../active-patches.md`, because
active/dormant status is duplicated there and a stale copy misleads the next
reader.

---

## 001_frame-state-capture.patch (archived 2026-10-19, was active 2026-10-17)

**What:** an opt-in copy of `ppu.ciram`, the 32 palette RAM entries and the 8 KB
pattern window, taken at **dot 1 of visible line 0**, plus four read-only
accessors (`cyc_render_frame_nametable` / `_palette` / `_chr` / `_color`) and
`cyc_render_capture_frame_state(bool)`. **77 insertions, 0 deletions.**

**Why written:** `cyc_render_nametable()`, `cyc_render_palette()` and
`cyc_render_chr()` read **live** state, and at a host callback on a frame
boundary that is the state the **next** frame will be drawn from — a game writes
its tiles, palette and CHR banking in vblank, which is the gap between one frame
finishing and the next starting. No host callback sits inside that gap: on this
ROM `frame_begin` and `frame_end` fire on the same dot, and the NMI runs after
both. The same idea as `cyc_render_line_*()` and the background capture, which are
already recorded *during* the frame, applied to the bytes a host reads.

Measured twice: the host's `frame_begin` and `frame_end` copies of all three were
byte-identical (0 of 2048 / 96 / 8192 bytes differing), and at frame 2600 of a town
route the map the boundary read was the **cave entrance and its dialog box**
("Hey!! There's a guy coming out of the cave!") while the frame on screen was the
town.

**Why archived:** its only consumer was a widescreen resolver, and that feature
was removed because **this cartridge has no off-screen world to widen into** —
the map is one nametable wide and the camera wraps (research §4.7). A patch whose
consumer is gone is a patch carried for a feature that does not exist, and the
78-line diff is no argument for keeping it.

**Verified while active:** frame logs byte-identical to the stock build with the
feature on and off, at 54,196,812 bytes over 400 frames, and identical again to a
no-feature run — nothing touched guest state. `tools/tas/diff_tas.py` over the
60-frame boot produced output identical to the unpatched baseline, line for line.
The captured nametable rendered the town where the boundary read gave the cave.

**Blast radius:** none for a game that does not ask. One branch per line when
off, and each accessor is then the identical live read.

**The trap, if you revive it:** `runner/cyc/hw_ppu.c` is **mixed CRLF/LF
upstream**. Editing it with anything that normalises line endings rewrites the
whole file — a 4-line change reads as a 2,900-line diff — and `git diff` then
emits LF-only context that `git apply` cannot match against the worktree. The
hunk in the archived file carries explicit CRs on every body line for exactly
that reason; **regenerating it with a tool that drops them produces a patch that
reports `skipped` and never says why.** Keep it a bare `-p1` diff, too:
`setup.sh` uses `git apply`, and `git am` would rewrite the submodule's history,
which this project never does.

**Revive if:** a feature needs the frame's **own** nametable, palette or CHR
window — margin *sprites* being the obvious one, since the sibling project reads
its game's records rather than the nametable — or upstream grows a general
per-frame snapshot of its own. Re-measure the two figures above before trusting
them on a longer route; both were measured on a boot and a single town frame.

**Afterlife:** upstreamable as-is. It is the same technique already used twice in
the same file for two other pieces of state.