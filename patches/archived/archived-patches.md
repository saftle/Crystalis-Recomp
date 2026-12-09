# Archived patches

Patches below are **dormant**. `setup.sh` globs `patches/*.patch` one level
deep, so nothing in `archived/` is applied. The submodule stays at its pinned
revision with only the active patches on top.

To revive one, move the file to `patches/` and re-read its **Revive if** line
first — that condition is what made it worth keeping, and it can change in both
directions. Then update both this file and `../active-patches.md`, because
active/dormant status is duplicated there and a stale copy misleads the next
reader.

---

## 002_window-follows-picture.patch (archived 2026-10-21, written 2026-10-19)

**What:** the SDL window is resized when the **presented picture's** size
changes, not only when the settings change. `ensure_texture()` already
recreates the texture and updates the renderer's logical size; the patch adds
the window resize that follows it. 17 insertions, 0 deletions.

**Why written:** a capture made in the window showed the 21:9 picture
**squashed** into a 248-wide window, with 81 rows of uninitialised texture
memory below it. The texture had been recreated at the new size, the logical
size had followed it, and the window had not — so the picture was scaled into a
window of the old size and the rows the new texture was never written into
showed as whatever was in the memory.

**Why archived:** the widescreen feature **stopped needing it**, and the fix
was on this side of the boundary rather than the engine's. The engine recreates
the texture whenever the picture's size changes, and the window is created at
the size of the first picture it is given — so a host that presents **one size
for the whole run** never changes size and never triggers the bug. The
widescreen feature now asks for a **fixed width once**, when it is enabled, and
never touches it again; the camera's pannability decides only whether the
**margin** is painted. Research §21.17 records the reasoning and the sibling
project's order of calls (`cyc_video_set_mode(NES_VIDEO_STOCK)` first, then
`cyc_video_request_width()`, because requesting a width clears the mode).

**So the patch is dormant because the bug is unreachable, not because it is
wrong.** A host that changes the presented size mid-run — a host that asks for
a different width when the screen changes, or a game that changes its own
resolution — would hit it again.

**The trap, if you revive it:** the patch touches `runner/cyc/cyc_sdl.c`, which
is **not** one of the three files `001-frame-state-capture` touches, so the two
patches do not conflict. But `setup.sh` applies `patches/*.patch` in filename
order, and both hunks are against a file the engine owns — re-verify that the
hunk still applies after any submodule bump, and regenerate it with `git diff`
rather than hand-editing it, so the CRLF/LF state of the file is preserved
(the same trap `001` records for `hw_ppu.c`).

**Revive if:** a host presents **more than one picture size in a run** — the
engine's own `ensure_texture()` will recreate the texture, and the window will
be wrong until the settings are touched. The narrower fix, if the host can
avoid changing size, is the sibling's: ask for the width once and leave it
alone. This patch is for the hosts that cannot.

**Afterlife:** upstreamable as-is, and worth raising with the engine
maintainers either way: "the window follows the logical size" is a one-line
change that removes a whole class of squashed-picture capture.

---

## 001_frame-state-capture.patch (archived 2026-10-19, was active 2026-10-17)

> **REVIVED, then archived again.** This patch was written on 2026-10-17,
> archived on 2026-10-19 because its only consumer — a widescreen resolver —
> was removed on the measurement that *this cartridge has no off-screen world to
> widen into*. **That measurement was wrong.** The map is wider than the screen
> and the game streams it into the nametable as the camera walks (research §19),
> so the resolver was rebuilt on the same patch, and the patch was revived the
> same day. **It is ACTIVE now** — see [`../active-patches.md`](../active-patches.md).
>
> The original archive note is kept below because it records the reasoning that
> was wrong, and why.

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
both. The same idea as `cyc_render_line_*()` and the background capture, which
are already recorded *during* the frame, applied to the bytes a host reads.

Measured twice: the host's `frame_begin` and `frame_end` copies of all three were
byte-identical (0 of 2048 / 96 / 8192 bytes differing), and at frame 2600 of a town
route the map the boundary read was the **cave entrance and its dialog box**
("Hey!! There's a guy coming out of the cave!") while the frame on screen was the
town.

**Why archived the first time:** its only consumer was a widescreen resolver, and
that feature was removed because **this cartridge has no off-screen world to
widen into** — the map is one nametable wide and the camera wraps (research
§4.7). A patch whose consumer is gone is a patch carried for a feature that does
not exist, and the 78-line diff is no argument for keeping it.

**Verified while active:** frame logs byte-identical to the stock build with the
feature on and off, at 54,196,812 bytes over 400 frames, and identical again to a
no-feature run — nothing touched guest state. `tools/tas/diff_tas.py` over the
60-frame boot produced output identical to the unpatched baseline, line for line.
The captured nametable rendered the town where the boundary read gave the cave.

**Blast radius:** none for a game that does not ask. One branch per line when
off, and each accessor is then the identical live read.

**The trap, if you ever have to rebuild it:** `runner/cyc/hw_ppu.c` is **mixed
CRLF/LF upstream**. Editing it with anything that normalises line endings
rewrites the whole file — a 4-line change reads as a 2,900-line diff — and
`git diff` then emits LF-only context that `git apply` cannot match against the
worktree. The hunk in the archived file carries explicit CRs on every body line
for exactly that reason; **regenerating it with a tool that drops them produces a
patch that reports `skipped` and never says why.** Keep it a bare `-p1` diff,
too: `setup.sh` uses `git apply`, and `git am` would rewrite the submodule's
history, which this project never does.

**Afterlife:** upstreamable as-is. It is the same technique already used twice
in the same file for two other pieces of state.
