# Widescreen — the decode, the gate, and the design record

> **Current state first.** The shipped feature (§23) decodes the whole
> location from ROM at the camera's absolute position and clips to the
> location rectangle. §§20–22 below are the measurements that led there —
> the strip-and-count margins (§20), the first design and its engine
> contract (§21), and the RCRness model (§22) — kept as the record of what
> was tried, measured, and superseded. Section numbers are preserved from
> `research.md`, where stubs under §§20–23 point here, because
> `research §N` is cited from `src/`, `AGENTS.md`, and `docs/plan.md`.
> Gates for the shipped feature live in [`verification.md`](verification.md);
> traps in [`known-issues.md`](known-issues.md).

## The shipped model, in one page (§23 condensed)

- A **location** (`$6C`) is a grid of 256×240 screens, each 240 raw metatile
  bytes in ROM. The camera is absolute (`$3C–$3F`, clamped by the game to
  the location rectangle); the displayed scroll is the clamped camera plus
  `($3A,$3B)`, latched at `$07D8–$07DB` — read the latch, never `$02–$05`.
- The host **decodes the location** (MapData `$8300` table → layout/graphics
  → tileset corners/attributes/flag-alternatives → screen blocks) inside one
  isolated scope via the game's `$C40E` bank helper, then renders pattern
  planes from the **build-time CHR cache** (the location's own banks applied
  via `$F883` at decode time) with the frame's captured palette.
- **World Y is `shownY + y`, plain** — never modulo within a screen. Outside
  `[0, W*256) × [0, H*240)` is solid black in the margins; over native cols
  the machine's own cyclic-nametable art stays.
- **Gate:** decoded tiles/attributes vs the machine's captured NT over the
  24-row playfield window. Correct decode mismatches only streamer-lag
  transients (≤~10% worst settled frame); wrong decode ≥~19%. Threshold
  15% on UI-classified cells (≤32); young locations (<40f) paint through
  the entry sweep. Cache flip waits for `$62FC/$62FD` to match the layout.
- **Repaint** is per tile column (`s_col_dirty`), gate-detected, plus the
  two entering-edge art columns under `redraw_edges`. Three protections:
  sprite-covered pixels keep the machine composite, outside-rectangle
  native cols keep machine art, the last map row is never repainted.
- **Margin sprites** are captured read-only at DrawMetasprite
  (`$8331/$8380` loop tops, `$8268` entry; bank `$0E`), painted by ownership
  from keyed persistent records, and synthesised from display records for
  objects the game has never emitted. Hooks return 0; frame log is
  byte-identical with the feature on.

The full §23 record — including the thirteen live-capture corrections —
follows after §§20–22, in its original order.

---
## 20. The Margins: The Map's Own Pixels, Counted

§19.5 left one piece: the game's placement of the map's columns in the nametable
is not the scroll's, so the margin had to learn the placement from the
streaming's ORDER. It does not have to. There is a simpler model, and it is
measured here.

### 20.1 The map does not move; the picture slides over it

The picture in front of the camera is a **window onto a stationary map**. The
camera's map position is therefore a single number, and the picture's column
`j` shows the map's pixel `map_x + j`. The margin is that same map, at the
columns beside the window.

The camera's position is **COUNTED**, not read. The scroll's own nine bits name
a cylinder — the map is 65 tiles and the scroll is 64 — so a column 33 tiles east
of the camera is the same number as one 31 tiles west. Reading the scroll put
the town's house on the far side of the canvas, **mirrored**, where the border
wall should have been. Counting the scroll's *changes* never aliases.

### 20.2 The crop cuts a hole in the MIDDLE of the canvas

The canvas is one continuous map, and the crop removes the native picture's own
**eight left fill columns** from the **middle** of it — the PPU's left-column
fill, which the background pipeline cannot output a pixel for. The presented
image is therefore

```
[west margin 135][native columns 8..255 = 248][east margin 135] = 518
```

and the **west margin has to supply those eight columns back**, or the map has
an eight-column hole at the seam. The margin's columns are:

| | map column |
|---|---|
| west margin, presented column `p` (0..134) | `map_x + p - 127` |
| native column `j` (8..255) | `map_x + j` |
| east margin, presented column `q` (0..134) | `map_x + 256 + q` |

One continuous run of 518 map columns, no hole and no repeat. The west margin's
last column is `map_x + 7` — the column immediately west of native column 8 —
and the east margin's first is `map_x + 256`, the column immediately east of
native column 255.

### 20.3 The map's art changes over time, and the town animates

The map's columns stay where they are, but the map's art is **not frozen**.
Measured with the camera completely stationary in the town, over 40 frames:

> **9,938 of 47,616 playfield background pixels changed — 18.1%.**

The water flows and the torches burn. Two things follow, and both were mistaken
for bugs before they were measured:

- a cell written twice with different art is the **game's animation**, not a
  miscounted position, so the strip is written every frame and the latest
  sighting wins;
- a comparison of two frames' art never matches **completely**. The margin's
  columns match the frame that drew them on ~98% of rows.

The position counting is checked by the **gate** instead, which compares the
strip against the picture at the camera's own position every frame: a miscount
would put the wrong art there and the gate would refuse the margin.

### 20.4 What the margin's art is, and where it comes from

The east margin's 135 columns at frame 2920 are the native block's columns
**104..238** at frame 2760 — and `256 - move` is exactly what the map's
arithmetic names, with `move` the camera's travel between the two frames. The
counted camera position is **1024** at frame 2760 and **872** at frame 2920, so it
moved **152** west, and the margin's first column is the map column
`872 + 256 = 1128`, which is the block's column `1128 - 1024 = 104`.

**The 8 is the crop's, and it is where the arithmetic gets confusing.** The
block the comparison uses is the **presented** one, which starts at the native's
column 8 because the crop took the native picture's own eight left fill columns
out of it. So the presented block's column `k` is the map column
`map_x + k + 8`, and the margin's first column lands on the presented block's
column `1128 - 1024 - 8 = 96` — which is the native's column 104. **Measured:**
the best matching offset is **96** of the presented block, at 729 of 25,920
pixels differing (2.81%), while the neighbours of a tile either side are at 34%
and 50%. The art is repetitive, so several offsets score similarly, and the
prediction is the one that wins.

The predicted offset beats **every other offset** at 20 of 21 candidate frames.

The west margin is tested differently, because each of its columns was drawn at a
**different** frame: the camera walking back east overwrites the column it
passes, one column at a time. Each column matches the frame that drew it, at the
native column the arithmetic names, on 5 of 6 testable columns (the sixth
is a column the camera drew mid-turn).

The gate passes on **3,898 of 3,900** frames of the town capture. The two it
declines are the boot fade at frame 6 — where the world is stale and declining is
right — and frame 3237.

### 20.5 The margin's extent is the map's, and it is contiguous

**The map's art is one run, and the canvas is a window onto it.** At frame 2920
the camera has walked **east**, and at frame 3200 it has walked back **west**,
and the map's art follows it in both cases:

| | presented | the picture | the map's art | west of the picture | east |
|---|---|---|---|---|---|
| **frame 2920** | | | | | |
| 16:9 | 394 | 73..320 | 73..393 | 0 | **73** (the whole margin) |
| 21:9 | 518 | 135..382 | 135..517 | 0 | **135** (the whole margin) |
| 32:9 | 790 | 271..518 | 271..670 | 0 | **152** |
| **frame 3200** | | | | | |
| 16:9 | 394 | 73..320 | 0..320 | **73** (the whole margin) | 0 |
| 21:9 | 518 | 135..382 | 0..382 | **135** (the whole margin) | 0 |
| 32:9 | 790 | 271..518 | 117..518 | **154** | 0 |

**Read the 32:9 rows against the 16:9 ones and the model is visible.** At frame
2920 the 16:9 canvas shows map columns `map_x+8 .. map_x+328`, the 21:9 shows
`map_x+8 .. map_x+390` and the 32:9 shows `map_x+8 .. map_x+407` — **the same
run of map, cut off by the canvas**. The art reaches the canvas's edge at the
narrow aspects and stops at the map's own edge at the wide one. That is the whole
claim: **the margin's extent is the map's, and the canvas is a window onto it**,
so a wider canvas shows more of the same map rather than a different thing.

At frame 3200 the run is the other way round: the camera walked back west, so the
art runs from the map's western edge to the picture's eastern edge, and the east
margin is empty because the game has not drawn anything east of where the camera
has been.

**The measurement that produced this table is `tools/ws_frames.py`, and its
backdrop reference is the thing to read before trusting it.** The backdrop is the
game's palette entry 0, and the compositor fills the margin's status-bar band
with it — so **the bottom-left pixel of the presented frame is always the
backdrop**. The obvious reference, the pixel at (2, 2), is in the **west margin**,
and the moment the margin has any art in it that pixel becomes an art colour and
every backdrop column in the east margin reads as art. An earlier version of this
table was measured that way, and it reported 82 columns of art in an east margin
that holds none.

### 20.6 The reported artefact is gone

The user captured frame 2601 of the town with the old build and reported the
right margin showing a mirrored copy of the house where the border wall should
be. Against that capture:

| | east margin columns carrying art |
|---|---|
| the user's capture | **128 of 135** — a mirrored duplicate of the house |
| the build as it now stands | **0 of 135** — blank, as asked |

The west margin goes from **1 of 135** to **0 of 135**, and the native block is
identical to the user's capture on 47,105 of 47,120 pixels; the remainder is the
town's own animation over the one frame of difference.

**The backdrop reference for that count is the same one §20.5 names** — the
bottom-left pixel of the presented frame, which is in the margin's status-bar
band and is therefore always the game's palette entry 0. Read from (2, 2) it
would be the west margin's art colour on any frame where the west margin has
art, and every backdrop column in the east margin would count as art.

### 20.6.1 Where the map is, and what it would take to show the part you have not walked

**The map is not in RAM, and the camera is not either.** Measured from the
engine's own `--mem-out` dump, in the town:

| | |
|---|---|
| the 8 KB battery RAM, live bytes | **1,625**, in runs of 123, 137, 45, 32, 128, 80, 81, 18, 9… — the HUD's 256-byte tile window at `$6000`, the attributes, the palettes, the descriptors, the flags, the inventories, and the three save blocks |
| **the longest run in it** | **under 512 bytes** — and a 32×30 tile map would need **1,024** |
| the camera | not in RAM: it was searched for as a byte, as a 16-bit little-endian value, in tiles and in pixels, against four hypotheses, and found in none of them (§19.3). **The game computes it.** |

**So the map is in ROM**, in the game's own self-describing blocks — 173 of them
(§18.8). The town's is at PRG `0x259D0`: `D2 99 20 20`, a pointer to its own
width byte, W = H = `$20`, and 1,024 bytes of tile data behind it, with the
next block's header immediately after at `0x25DD4`.

**WHICH MEANS THE PART YOU HAVE NOT WALKED IS ALREADY THERE, AND THE WORK IS
KNOWN.** Three steps, in order:

1. **Find the chunk east of the camera.** The map's chunks are listed in the
   game's own screen builder as a sequence of `LDA $xxxx / STA $8E` pairs, so
   the sequence can be **parsed out of the ROM**. There is no table to look it up
   in (§18.8) and there does not need to be: the sequence is right there.
2. **Put the chunk's tiles in the nametable.** The engine's mod API does this
   exactly, and exactly this way: `cyc_mod_isolate_begin()` makes the machine a
   scratch copy, `cyc_mod_poke()` writes the drawer's source pointer `$8E/$8F`
   "exactly as a CPU store would change them", and `cyc_mod_call()` JSRs to the
   game's **own drawer** with it. No clock runs, and the machine is restored
   bit-for-bit afterwards, so the guest never sees it.
3. **Turn those tiles into pixels.** An isolated call runs **no PPU dots**, so it
   cannot produce pixels itself — the nametable holds tiles. This is the
   reconstruction, and §19.4 measured it as **exact to 0.31%** with the
   frame-state patch that is already active.

**AND HERE IS THE THING WORTH SAYING OUT LOUD: step 3 is the only thing
standing between the feature and the whole map, and the rule that forbids it
(§21.9) was written for a different danger.** The renderer of §20.6.4 is that
step 3, and it works. The world cache was wrong because
it **anchored a world coordinate on the camera** (§21.13) — the camera wraps, so
one column was cached at two world positions. A re-render of the game's **own**
nametable, with the frame's **own** CHR and palette, has no camera in it at all.
**The two are not the same risk, and the rule that forbids the second was written
about the first.**

### 20.6.2 How the map's columns actually reach the nametable — and §18.2 was wrong

**§18.2 says the `$C67D` blitter "never draws the map", and that is WRONG.** It
measured the blitter over a 14,434-frame playthrough and found it firing on six
frames' worth of water and torch animation — **on a run whose camera does not
move for most of its length**. On a run where the camera *is* walking, the
blitter is the thing that streams the map.

**MEASURED, live, from the engine's own cycle trace** (`--trace-frame` gives the
PC and every bus access). The game's own writes put **one column into the
nametable every four frames, descending** — 31, 30, 29, 28 … — which is §19.2's
pattern, and the trace shows those writes come from the `$C67D` blitter and not
from the rectangle drawer at `$81F0`.

**AND THE DESCRIPTOR, READ LIVE, IS THE MAP'S COLUMN:**

The live descriptor the trace read at `$C67D` (listing omitted): it walks the 8 entries at `$6200`, loads the address high/low bytes to `$2006`, the length to `$0D`, the source index to Y, and copies `$6000,Y` to `$2007`.

At frame 2382 the live descriptor was: **the destination's low byte `$1F`, the
length `$1E` = 30, the source offset `$20` = 32.** So: **30 tiles, out of the
`$6000` window, into one nametable column** — and the length 30 is the map's
**30 rows**. The map is 30 rows tall and the column is the map's full height.

**AND THE WINDOW IS REFILLED FROM THE ROM.** The refill is at `$86FD`:

The refill loop at `$86FD` (listing omitted) copies 144 bytes from the ROM table at `$A77C` into the `$6000` window (and 24 attribute bytes from `$6078` to `$6100`).

**144 bytes copied from `$A77C` — a table in the ROM — into the `$6000` window**,
and 24 bytes of attributes duplicated from `$6078` to `$6100`. The copy loop
appears **once** in the whole 256 KB PRG, at 4 KB bank `$1E`, and `$A77C` is in
the *same* switchable slot — so **the map's data is in the ROM and the game's
PRG banking selects which chunk is live.**

**SO THE MAP AHEAD IS REACHABLE, and the missing piece is narrow:** which chunk
the map's column N belongs to. The map's chunks are in the ROM; the game picks
one by switching the bank; and `$C67D`'s descriptor says which 30 bytes of the
window go where.

### 20.6.3 A second bug in the feature's own count, found on the way

The renderer needs the map's row origin, and the feature's count is supposed to
be it. **They disagreed.** Measured: the count and the accessor agreed on the
map's row origin on only **693 of 3,200 frames**, and they differed by a
constant that changed at each screen change — 236, 192, 200, 8, 3.

The reason is that the count follows the scroll's **changes**, and a screen change
moves the scroll by more than the count can follow: `crys_ws_delta()` takes the
smaller way round, so the count ends up somewhere else. **The fix is to
re-anchor the count to the scroll when the world is cleared** — a screen change
empties the strip, so there is nothing for the count to be inconsistent with.
After it: **3,200 of 3,200 frames agree**, and the margin's output is **unchanged**
(the west margin's 8×8 blocks carrying art is identical on every frame checked).

That is a real correctness fix to the feature and it costs nothing: the strip's
contents and indices were already consistent with each other, and now they are
consistent with the *game's* scroll as well, which is what lets the renderer and
the strip share one vertical origin.

**AND THE RENDERER-FED STRIP, WHICH IS NOT SHIPPED.** Filling the strip from the
reconstruction instead of from the machine's picture would give the margin the
map's **full height** — the nametable holds all 30 rows and the picture shows
only 24 — and **measured, it does**: the west margin's 8×8 blocks carrying art
go from **67–74% to 82–94%**, and the rows it adds are the map's, not
invention.

**It is not shipped, because it was not PROVEN to put the right pixels there.**
Two attempts were made to confirm it and one of them put visible wrong art in
the margin — the "blue stripes" — and the cause was a **one-row** mistake in the
renderer: the map's continuation past the playfield was started from line 191,
**which is already the status bar's line on a town frame**, so the map's bottom
48 rows were continued from the HUD's scroll. That was found and fixed, and the
remaining question — whether the renderer's output is the map's art at the map's
position, pixel for pixel, over a whole capture — is **not yet answered**.

**So the rule this project holds itself to is the one that decides it: a margin
showing real map art in the wrong place is worse than a margin showing nothing,
and a diagnostic that cannot fail is not a diagnostic.** The renderer is kept,
measured, and scored by a diagnostic that can fail; the FILL stays on the
machine's own pixels until the renderer's output is shown to be the map's art at
the map's position, over a whole capture, with a gate that would catch it if it
were not.

### 20.6.4 The renderer, built and measured

**`src/crys_recon.c` exists and it works.** It rebuilds the playfield from the
frame's own nametable, CHR and palette and is scored against the machine's own
background capture, pixel for pixel:

| | |
|---|---|
| the town walk, 3,200 frames, columns 8..255 | **2.48%** of the pixels differ |
| the boot and the title, 1,100 frames | **1.37%** |
| the difference map, frame 2601 | **the top 176 rows are EXACT**; the error is confined to the band below the game's mid-frame scroll split |

**Three things had to be right, and only two of them were obvious.**

1. **The attributes are at `$23C0`, not `$2400`.** The attribute table is the last
   64 bytes of the 1 KB nametable page, and **on this cartridge `$2400` is the
   SAME PAGE as `$2000`** (§4.6). Reading them from `$2400` reads the nametable's
   first bytes, every tile is given the wrong palette, and **36.83%** of the
   picture differs. It is the same mistake as everywhere else in this project: a
   fact about the *window* read as a fact about the *map*.
2. **Each line's own scroll, not line 0's.** The game splits the scroll
   mid-frame, so a screen is a stack of bands with different scrolls, and one
   scroll for the whole picture is right only for the band line 0 is in.
3. **The vertical accessor is wrong by a constant in the band below the split**,
   which is §4.11.1's "+3 coarse rows" — and it is **calibratable at runtime**,
   because the machine's own background capture is the truth for the band above
   the split, and the bands are discoverable from the scroll's discontinuities.

**AND THE ANSWER TO "does this replace the strip or add to it" IS: IT ADDS, AND
THE WAY IT ADDS IS THE INTERESTING PART.**

| what the margin shows | where it comes from | today |
|---|---|---|
| the camera's own columns | **the machine's own picture** — exact, and already there | ✓ already used |
| the map's rows the camera is **not** showing | **the renderer** — the nametable has all 30 rows | ✗ the strip only learns the 24 the camera shows |
| the columns the camera has **passed** | the strip | ✓ |
| the columns **ahead** | the renderer, on a chunk the game is asked to draw | ✗ |

**So the renderer alone, with no isolated call and no chunk sequence, fixes two
of the three defects the feature has.** The margin's **holes** go, because the
map's rows come from the nametable instead of from what the camera happened to
sweep; and the margin's **staleness** goes, because the map is re-rendered
**fresh** every frame instead of being a memory of the camera's last visit.
**The isolated call and the chunk sequence are what reach the map AHEAD, and
they are a separate, larger piece of work.**

**AND THE PREMISE CHECKS OUT, which was worth measuring: the map does NOT wrap.**
At frame 2920 the east margin's 135 columns are **0 of 135** identical to the
picture's own columns, so the margin is showing genuine map columns and not the
picture's left edge coming round. That is §19's claim, and it is the one the
whole feature rests on.

### 20.7 What ships, and what is still open

**Ships**: `crystalis.widescreen`, presenting 16:9 / 21:9 / 32:9, **off by
default**. The centre of a wide frame is the machine's own picture, copied
verbatim; the guest is never touched. The widths are computed from the
**cropped** 222 rows and not from 240 — the engine's own 240-row figures
(426 / 560 / 854) would silently ship 34:9 against a cropped picture.

**Still open**:

* **The map ahead is black**, because the game has not drawn it. That is the
  cartridge's limit, not the mod's: the game streams the map in as the camera
  walks, and the map the game has not drawn is **in ROM**, in the game's own
  blocks. **§20.6.1 has the route and the three steps** — the chunk sequence is
  in the code, the engine can ask the game to draw a chunk in isolation, and the
  pixels need a re-render that §19.4 measured as exact. It is a separate piece
  of work, and the one decision it needs is whether to lift §21.9's ban on
  re-rendering, which that rule was written about the camera-anchored world
  cache and not about this.
* **The vertical origin is not tracked.** The map's rows are indexed by the
  camera's counted vertical position, which is **wrapped into the map's 240-px
  vertical cylinder** (§20.8) so it cannot walk off the strip, and whose
  *movement* is the raw scroll delta taken modulo that cylinder, so the page
  bit's pollution cannot throw it out by 240 rows. What is still not learned is
  the map's *origin* in the vertical — which screen the game last drew — and the
  practical effect is the same as the horizontal: the world is emptied when the
  game draws a new screen.
* The feature is **off by default** until the above is settled.

### 20.8 A vertical camera move, and the page bit under the playfield's feet

**Found from a windowed capture, and it took two reports to get right.** The
symptom: **moving vertically made the margin vanish**, and the map had to be
walked horizontally to come back. In the first capture that reported it, the
town's margin at frame 3101 was full of the map and at frame 3111 — ten frames
later, after the player had walked UP — it was **backdrop on both sides**, with
the picture alone in the middle.

**There were two causes, and fixing the first one made the symptom worse.**

**THE FIRST: A VERTICAL PAN LOOKS LIKE A NEW SCREEN.** The world is cleared when
the game draws a different screen, and the test for that was "the camera did not
move and more than 200 columns changed". A vertical pan moves **the whole
picture**, so every column changed, and the camera's *horizontal* movement was
the only movement the test looked at — a vertical pan moves no columns
horizontally, so `moved == 0` and the test fired. **Every vertical camera move
threw the map away.**

The fix is to shift the comparison vertically as well, by the camera's vertical
movement, and to require that the camera did not move **at all**:

```
before:  moved == 0                  && changed > 200  -> clear
after:   moved == 0 && vmoved == 0   && changed > 200  -> clear
```

**And that fix is not enough — it is what the SECOND capture caught.** With the
world no longer thrown away, the margin came back, and it came back **wrong**:
the map's art in the margins sat at a different height from the art in the
picture, so there was a **seam** across the canvas at the margin's edge, and
walking horizontally replaced the art with the right art a piece at a time. A
blank margin is obviously wrong; **a misaligned margin is the one failure this
feature must never have**, and the first fix turned the first into the second.

**THE SECOND, AND THE ACTUAL CAUSE: THE ACCESSOR'S VERTICAL VALUE IS POLLUTED
BY THE PAGE BIT.** The counted vertical position is the scroll's change from one
frame to the next, and the scroll's value is read with
`cyc_render_line_scroll_y()`, which is

```
((v >> 11) & 1) * 240 + ((v >> 5) & 31) * 8 + ((v >> 12) & 7)
```

**The page bit is `v` bit 11, and it belongs to the STATUS BAR's address** — the
MMC3 IRQ handler rewrites `$2006` mid-frame, and the page bit moves with it.
So the accessor's value is the playfield's scroll **plus a multiple of 240**,
and it JUMPS by 240 (or 242, or 478) while the camera moved two pixels.

**MEASURED, on the capture that reported it.** At frame 2721 the raw delta was
**-242** where the camera moved **-2** — and `-242 mod 240` is `-2`. The count
took the raw difference, so from that frame on it was **240 rows out**, forever.
The count then wrapped at 480, which put it back by luck, and then it was out
again: the margin's art was the right map at the right column and the **wrong
row**.

**The fix is that 240 is not a guess.** The PPU's coarse Y wraps at **30 rows**
and toggles the page bit, so the map's vertical world is a cylinder of **30
rows = 240 pixels**, and the page bit is exactly a multiple of it. So:

* the **movement** is the raw delta taken **modulo 240**, signed into
  [-120, +120);
* the **count** is wrapped into the same 240;
* the **strip's rows** are indexed modulo it, and the strip is 240 rows tall
  rather than 480 — which also halves its memory.

**WHAT IT COST AND WHAT IT BOUGHT:**

| | the first fix | after the page bit |
|---|---|---|
| the world was cleared (5,451-frame capture) | 27 → 16 | **16** |
| the gate declined | 691 → 116 | **111** |
| the counted vertical position's range | −486..231 | **0..239** |
| the margin's art at the predicted map column **and row** | — | **matches, on every frame sampled** |

**The 16 clears that remain are genuine screen changes** — the boot fade, a START
press, the town's entry, a fade into the desert screen — and each was checked by
looking at the frames.

**AND A HYPOTHESIS THAT WAS MEASURED AND FALSIFIED.** The scroll is written in
vblank, so a frame is drawn with the scroll the frame *before* it set — which
makes it very plausible that the picture moves a frame behind the register, and
that the comparison should use the previous frame's delta. **Measured: that is
worse.** 25 clears against 16, and the reported frames go back to losing the
margin. **The register and the picture move together here.**

**The lesson, and it is the one worth keeping.** The first fix was correct and
it was **not enough**, and the only reason the second half was found is that
**the symptom changed shape and was reported again** — a blank margin became a
misaligned one, and a reader who had been told "fixed" looked again. **A fix
that changes a symptom is not a fix that has been checked.** The measure that
settled the second half was not the picture but the **accessor's own value
against the picture's movement**, frame by frame, over the whole capture.

### 20.8.1 What is left, and it is a limit rather than a bug

**A third report, from the same capture, and this one is a property of the
design rather than an error in it.** With both fixes in, the margin no longer
flashes off on a vertical move — the west margin at frame 2721 goes from
**empty** to **full of the town** — and the position is right: the margin's
columns match the machine's own picture at the correct map column **and** the
correct map row (exactly, on 71% of the rows; the rest is the town's own
animation), and the counted horizontal movement agrees with the picture's on all
but 12 of 300 sampled frames, those being the ±1 fine-scroll.

**But the margin is a MEMORY, and the town moves on without it.** Measured on
the frame at 2811, the margin's art came from **frames 2228 to 2332** — five
hundred frames earlier — because the camera has not been over those columns
since. And the town's water flows and its torches burn, so what the margin
shows is the map **as it was**, frozen, while the picture beside it shows the
map **as it is**. That is the "stale", and it is why the margin does not match
the picture.

**And the margin is never more than about half full**, because the machine
only ever shows a 24-row band of a 30-row map, so the feature learns a column's
rows only as the camera sweeps them. A vertical move puts the margin onto map
rows that were never swept at those columns: blank, and back again when the
camera returns. That is the "flashing off" that remains.

**THE MEASURE THAT SETTLED ALL OF IT, AND IT IS NOT THE HEADLESS ONE.** A
headless replay of the capture's vector is a **different run** — the native
blocks differ on 35% of the pixels at frame 2721 — so every measurement taken
headlessly is of a different game. A **windowed** replay of the same vector
(the capture script's `CRYS_VECTOR` mode) is **bit-identical** to the capture:
0 of 55,056 pixels differ at every frame checked. **Every question about a
capture has to be asked of the windowed replay**, and the headless one answers
a different question.

**WHAT WOULD ACTUALLY FIX IT, and it is a design decision rather than a bug
fix.** The margin is stale because the feature only learns the 24 rows the
camera is showing, and the machine's own nametable — which the game rewrites
as it streams each new column in, **all 32 rows of it** — holds the full
height. Learning the full height means re-rendering the nametable's tiles into
pixels, which is the reconstruction §21.9 rules out, and even then the
nametable only holds the **current** 32 columns, so the older ones would still
be as old as the camera's last visit. The alternative is to stop claiming the
margin shows the map, and to present it for what it is: the map the camera has
already walked over.

### 20.9 The map's lines, the gate, and two instruments that measured the wrong thing

**THE SCREEN IS A STACK OF BANDS, NOT ONE SCROLL.** The game splits the frame's
scroll mid-frame (§4.7, §9), so a screen is several bands, each with its own
scroll, and the bottom band is the status bar, pinned at world x 0 by the MMC3
IRQ handler. On a town frame the bands are rows 0..191 in two or three pieces
plus the status bar at 192..239:

```
f2600  y   0.. 24  sx=257  sy=215..239     <- the town's top band
       y  25..113  sx=  1  sy=  0.. 88     <- a DIFFERENT scroll
       y 114..190  sx=257  sy= 89..165
       y 191..239  sx=  0  sy=435..479     <- the status bar
```

**A band with a different scroll X is showing a different part of the world**,
and putting it into the strip at the camera's columns would put real pixels in
the wrong place — the one thing this feature must never do. So the map's lines
are the bands that share the camera's scroll, and the status bar is excluded by
its fixed place on this cartridge (its box's outer edge ends at y=225 and the
crop takes the 14 rows below it).

**THE VERTICAL ACCESSOR IS NOT USED FOR THAT, AND MUST NOT BE.** §4.11.1 measures
`cyc_render_line_scroll_y()` as **three coarse rows wrong on 144 of the 192
playfield lines** — an error that varies by line, so no constant offset fits it.
A map-line test built on it accepted **25 of the 192** playfield rows on 38 of 50
sampled frames, because a band that starts a fresh vertical scroll is not
"continuous" with line 0. **The horizontal accessor is sound**, and the test now
uses it alone.

**What it cost and what it bought, measured over the 3,900-frame town walk:**

| | before | after |
|---|---|---|
| cells the gate compared | 961,188 | **1,938,212** |
| disagreements | 463 (0.048%) | 1,259 (0.065%) |
| frames the gate declined | 1 | 2 (the extra one is the boot fade, where declining is right) |
| the margin's art, every presented frame | — | **unchanged** |

So the change is **behaviourally identical on the picture** and **doubles the
gate's coverage**: the same position counting is now checked against twice as
many of the strip's own cells. The vertical accessor is still read, but only for
the frame-to-frame **difference** the camera's movement is counted from, and a
constant per-line error cancels in a difference.

**AND TWO INSTRUMENTS WERE MEASURING THE WRONG THING.** Both are committed, and
both produced numbers that looked like measurements:

* **The presented picture's geometry.** The tools took the native block to be
  256 columns wide at `(width - 256) // 2 + 8`. **It is 248 columns wide**, at
  `(width - 248) // 2`, because the crop takes the native picture's own eight
  left fill columns out of the **middle** of a wide canvas. The old figure was
  four columns too far right, which cut the margin short — and a margin four
  columns short looks like a margin with a gap in it, which is not a thing this
  feature can have. `tools/ws_strip.py` was worse: it was **a whole tile** out.
* **The backdrop reference.** See §20.5. Both `tools/ws_frames.py` and
  `tools/ws_margins.py` took the pixel at (2, 2) as the backdrop, and that pixel
  is in the **west margin**. The moment the margin had art in it, the reference
  became an art colour and every backdrop column in the east margin counted as
  art — which is how §20.5's earlier table reported 82 columns of art in an east
  margin that holds none.

**AND A COMPARISON WITH NOTHING TO COMPARE IS NOT A PASS.** The gate used to
treat "no cells to compare" as agreement, because there is nothing to disagree
with. That is the wrong reading: **if the camera's own position holds no known
cells, the strip says nothing about it, and the margin would then be painted
from cells the camera is NOT over** — real map art, in the wrong place, which
is the one failure this feature must never have.

The gate now **declines** when there is nothing to compare. Over the town walk
that is 357 of 3,900 frames — the frames right after the world was cleared, and
the boot — and it costs **nothing**: the margin's art is **identical on all 195
presented frames** before and after the change, because on those frames the
strip had been cleared and the margin had nothing to show anyway. The gate's own
numbers do not move: 1,938,212 cells compared and 1,259 disagreements (0.065%).

**The two changes are separate and both were needed.** The map-line fix is what
doubles the gate's coverage; the gate's own strictness is what stops it
passing vacuously. Neither substitutes for the other: a wider gate that can pass
on nothing is worse than a narrow one that cannot.

**The lesson, which is the same one twice: an instrument's reference has to be
checked against the thing it is meant to reference.** The geometry was four
columns out and the backdrop was a pixel in the wrong place, and both produced a
table that read as a measurement. And a gate has to be asked what it does when
it has nothing to say.

## 21. The Widescreen Feature's Design History and Its Engine Contract

The margins are built (§20). This section is the rest of the record: the design
the feature was **first** built on, the measurements that killed it, the engine
capabilities the feature depends on, and the constraints any implementation of
it must honour. It is written as a record of what was tried and measured, not
as instructions.

### 21.1 The design that was built first, and what it was for

The first widescreen design was **not** "more of the map". It was "**the screen
next door**": the game is a series of screens, and when the player walks off the
east edge of one, the game draws a *different* screen. So a widescreen margin
could show the room the player is about to walk into, captured by the machine
itself on an earlier visit.

The design had five parts:

| | |
|---|---|
| **Identity** | A **tolerant match** of the native 256×240 picture against cached screens. Matched at **13.5%** at the time, and the number is not load-bearing (§21.4). |
| **Content** | The picture, snapshotted when a screen change is detected. |
| **Adjacency** | On a screen change, record `edge(from, direction, to)` **in both directions**. One traversal teaches both halves of an edge. |
| **Neighbour** | `neighbour = edge(current_screen, held_direction)`. An unknown edge ⇒ backdrop. |
| **Render** | Copy `native` into the centre. Blit the neighbour's cached picture into the margin, minus the status bar band. |

The engine patch `001-frame-state-capture` was required for it, and it is active
(`patches/active-patches.md`; §21.7 says what it provides).

### 21.2 Why the neighbour-screen design was abandoned

**It was superseded by the map model, and the reason is worth recording
because it was the same mistake twice.** The neighbour-screen design assumed
the town's camera pans *within one screen* and that crossing an edge is a cut.
Research §18 walked the whole town and found the opposite: **the map is wider
than one screen and the game streams it through the nametable as the camera
walks** (§19). So:

- the town has **no adjacent screen at all** — its camera pans inside one screen
  and wraps, and research §18.6 found no discontinuity in 970 frames of a
  deliberate walk. **A map that pans within a single screen is exactly the case
  where there is no neighbour to show**;
- the feature's home is the areas that **cut** — dungeons, caves, the overworld —
  and the map that pans is the one screen where the neighbour design had nothing
  to say;
- and the *map* model (§19, §20) shows the map itself, which is the thing the
  feature is named for.

### 21.3 Cut detection — measured, and it needed three corrections

**The test: a screen cut is a frame that no translation of the previous frame
explains.** A camera pan is a pure translation of the nametable, so frame N is
frame N−1 moved by the camera delta; a cut replaces the content, so nothing in
the search box fits it. Search **±4 px on both axes** (the town pans in both,
and a horizontal-only test makes every vertical pan look like a cut), then take
the best residual.

| | value | job |
|---|---|---|
| coarse skip | **8%** raw delta | skip the 81-shift search on frames already calm. Pure optimisation |
| **cut threshold** | **15% residual** after the best shift | **this is the test** |

**The threshold is measured, not chosen.** The residual of every frame that
cleared the coarse skip falls into two populations with an **empty band between
them**:

```
  8% .. 10%    807  <- pans
 10% .. 12%     95  <- pans
 12% .. 14%      4  <- the pan tail
 14% .. 16%      0  <- EMPTY
 16% .. 18%      7  <- cuts
 22% .. 30%     51  <- cuts
 30% .. 101%   177  <- cuts
```

**906 frames below it, 239 above it.**

**Scored against ground truth, not just reported** — a detector never checked
against a known positive is not a measurement:

```
scored against the town dump (12 known cuts, 270 known pan frames):
  known cuts found     12/12   missed: []
  known pans fired on  0/270   CLEAN
```

**IT WAS VALIDATED LIVE, IN A BUILD THAT NO LONGER EXISTS.** A C version of the
same test ran in the real host over the real playthrough, and found **239 cuts,
every one of them the same frame the offline tool found** — the two sets
identical apart from a **uniform +1 frame-numbering offset**, with **zero
unmatched on either side**. Two languages, one test, every frame of a
14,434-frame playthrough.

**That C detector was removed when the design was replaced**, and so was the
`CRYS_WS_MAP` diagnostic that reported it. **The cut detector is not in the tree
any more**, and nothing in the shipped feature needs it: the map model does not
look for screen changes at all, it looks at where the camera has been. This
section is the record of the design that was abandoned, and its measurements are
kept because they are how the design was killed.

**The cost was 1.02 ms per frame** — 14.7 s over 14,434 frames against a
131.6 s baseline. **6% of a 60 fps budget**, paid only while the feature was on.

#### 21.3.1 Three corrections, each of which was a bug in the feature

The cut test alone is not enough, and each of these was found by looking at a
picture rather than by reasoning.

**1. A FADE IS NOT A SCREEN.** Thirty of the 239 cuts have a picture with
**three or fewer distinct colours** — the boot fade, the town entry, the death
and restart wipes. A flat picture carries no identity (two different dark rooms
are within a few percent of each other) and it is not a room, so it is not a
neighbour worth showing. **A cut whose picture has ≤ 3 distinct colours is
rejected.** This is cheap: a real screen's fifth colour appears in its first
few pixels.

**2. CUTS COME IN BURSTS, AND ONLY THE LAST ONE IS A SCREEN.** The gap between
consecutive cuts is **112 cuts at ≤ 5 frames and ZERO at 6** — the natural break
is exact, not chosen. The town entry is four cuts three frames apart (2263,
2266, 2269, 2272) and the first three are the wipe. Caching one of those puts
**a blend of two rooms in the margin: real pixels, in the wrong place**, which is
the one thing this feature must never do.

**So a cut is believed only after surviving 5 frames without another cut.** The
screen is identified with the picture **at** the cut — that is the camera's
origin, and the only view of a screen that will ever match another visit — and
the margin is a few frames late. The gap histogram is the justification: 127 of
239 cuts are believed, 112 are discarded as transition stages.

**3. THE DIRECTION IS THE ONE FROM THE FIRST CUT OF THE BURST.** The player is
walking when a transition *begins* and the direction is usually gone by the time
its later stages are seen: the transition at frames 2238..2272 has DOWN held at
2238 and nothing held at 2263..2272, because the game swallowed the input for
the duration of the wipe. Taking the last stage's direction loses the edge
entirely. **Keep the first cut's direction.**

### 21.4 Identity needs a tolerance — and the tolerance moved

On the **209 cuts that are not fades**, the distance from each cut to the nearest
already-cached screen is sharply bimodal:

```
  0.0 -  0.5%   111      <- exact revisits
  0.5 -  1.0%    10
  1.0 -  2.0%     7
  2.0 -  3.0%     3
  3.0 -  5.0%     0      <- EMPTY
  5.0 -  8.0%     2
  8.0 - 12.0%     4
 12.0 - 101%     72      <- new screens
```

**Every revisit lands at 3.00% or less; every new screen at 12.00% or more.**
**Use 4.00%** — in the empty band, and on the conservative side of it, because
a false merge puts the wrong room in the margin and a false split only costs a
duplicate cache entry.

**THE 13.50% THAT AN EARLIER DRAFT RECOMMENDED WAS MEASURED OVER A SET THAT
INCLUDED THE FADES, AND IT MERGED FIVE SCREENS THAT ARE NOT THE SAME SCREEN.**
The screen count with the fades removed is 78 at 5%, 77 at 8% and **72 at
13.5%** — so the earlier claim that the count is "insensitive to the tolerance
across an eight-point range" was an artefact of the fades, and it does not
survive the correction.

**The exact fingerprint does not work, and that is worth knowing why.** The
picture never repeats: median lifetime **1 frame**, 924 distinct pictures in
14,434 frames. CIRAM is no better — 924 snapshots, because the game repaints a
nametable column every ~8 frames even when nothing has changed (research §18.5).

### 21.5 How many screens, and how much memory

**47 distinct screens and 23 known edges** over the whole 14,434-frame
playthrough (the 27 block addresses in the ROM are a ROM-side upper bound, not
a count of what a player visits). **23 edges is not many**, and the reason is
the recorded playthrough, not the feature: that vector moves in **short taps** of
8–16 frames, so most of its screen changes are the game's own — the story, the
naming screen, the dungeon load, the death and restart — and the player is not
holding a direction at them. **A cut with no direction held records no edge**,
because a teleport, a warp and a respawn all look like one, and a false edge
puts a room in the wrong place. A played session with sustained walking would
learn far more.

At 1 byte/px a screen is 61,440 bytes, so 47 is **2.9 MB**. The cap is 96 slots
(5.6 MB) with least-recently-used eviction, because an unbounded cache is a
leak that only shows up after two hours of play.

**Store the BACKGROUND only.** The picture includes the player's sprite, and
freezing it into the margin is a bug that looks like a feature.
`cyc_render_capture_background()` / `cyc_render_background()` give the
background alone.

### 21.6 What `$6C` is, and why it is not the answer

Research §7.5 established that `$7DF0` in save block 2 is a **map / scene id**,
kept in zero-page **`$6C`**. That looks like a free screen identifier.
Measured over the same 14,434 frames it is **too coarse**: **8 distinct
values**, 18 contiguous segments, median lifetime 338 frames. It distinguishes
areas — dungeon, overworld, town, menus — and it **does not change at a screen
cut**. It is the *map*, which is exactly what a save file needs and not what
this feature needs. Recorded here so nobody re-derives it: **there is no
per-screen id in RAM that this project has found.**

### 21.7 The engine capabilities the feature depends on

All verified at pinned revision `2b4fcdb`, all in `runner/cyc/`:

| Mechanism | Symbol | File | What it does |
|---|---|---|---|
| Presented width | `cyc_video_request_width(int)` | `cyc_video.h:37` | Wider canvas (256–864, even). Queues if a window exists; applies at `cyc_sdl.c:1477`. |
| Compositor hook | `cyc_render_set_compositor(fn, user)` | `cyc_render.h:49` | Hands a `width×240` ARGB canvas plus the native 256×240 picture. Nonzero = "I painted it"; 0 = the engine pillarboxes. |
| Draw sprites | `cyc_render_sprites(out, w, h, native_x0, bg_opaque, place, user)` | `cyc_render.c:108` | OAM into a wide canvas. |
| Read the map | `cyc_render_nametable(ppu_addr)` | `cyc_render.h:85` | Mirroring-aware CIRAM read. |
| Read colour | `cyc_render_palette(int)` / `cyc_render_color(int)` | `cyc_render.c:90,92` | 6-bit index → ARGB. |
| **Machine's own frame** | the `native` picture handed to the compositor | `cyc_render.h:49` | The PPU's real 256×240 output for this frame, sprites included. **This is the feature's ground truth.** |
| Isolated guest calls | `cyc_mod_isolate_begin/end`, `cyc_mod_call(routine, regs)` | `cyc_mod.h:87–96` | Runs guest code with no clock, then restores the machine bit-for-bit. |
| Memory access | `cyc_mod_peek/poke`, `cyc_mod_regs/set_regs` | `cyc_mod.h:59–85` | CPU RAM, PRG RAM, cartridge RAM. |
| Host extras | `CycHostExtras` — `input`, `present`, frame callbacks | `cyc_host_extras.h:81` | Input callback already exists (it backs the playthrough recorder). |
| Mod packaging | `manifest.toml` + `NES_MOD_CONSTRUCTOR` + `nes_mod_register_activation_plugin` | `docs/MOD_PACKAGES.md` | Data-only `.nesmod`; native code is statically linked, activated by stable plugin ID. |
| Mid-frame observer | `hw_observe_line` + `cyc_run_observer` | `hw.h:55–70` | Host callback at an instruction boundary *inside* the frame. Stock, unpatched. |

**Critical constraint: at width 256 the compositor is not called at all.** A
"wide canvas" test at native width silently does nothing, and looks like a
passing one.

**Critical trap:** `cyc_render_sprites` hard-rejects `py >= 240` and
`cyc_render_color` hard-references `hw_frame_lines[239]`. **Extra columns are
fine; extra rows are not.** A taller-than-240 canvas cannot host a sprite through
that helper.

**Do not use `cyc_render_line_scroll_y()` to say WHERE a line is.** It reports
the row the PPU fetched **+3 coarse rows wrong on 144 of 192 playfield lines**
on this cart (research §4.11.1) — 24 world pixels, varying by line, so no
constant offset fixes it. Anything that re-expands the playfield from it is
broken.

**The map model uses it for one thing only: the frame-to-frame DIFFERENCE** the
camera's movement is counted from, and a constant per-line error cancels in a
difference. **It does not use it to decide which lines are the map's** — that is
decided by the horizontal accessor, which is sound (§20.9). A map-line test
built on the vertical accessor accepted 25 of the 192 playfield rows on 38 of 50
sampled frames.

### 21.8 The screen builder, and why the obvious design was wrong

**The obvious design** — decode the neighbour's block out of PRG and re-render
it — has three problems, and each one is disqualifying on its own:

1. **You cannot find the block.** The address is an immediate operand, and the
   adjacency is not in data at all.
2. **You cannot re-render it correctly.** `cyc_render_chr` reads through the
   *live* CHR mapping and colour comes from live palette RAM, both of which
   belong to the screen the player is **on**. If the adjacent screen uses a
   different CHR bank or a different palette blit, you render the right tiles in
   the wrong colours.
3. **You would be reconstructing**, which is forbidden (§21.9) and which this
   project's own documented history says does not work on this cart.

**The block format.** The rectangle drawer at `$81F0` reads a self-describing
ROM block:

```
+0  lo ┐ pointer to +2  (self-referential: the block points at its own W byte)
+1  hi ┘
+2  W    width in tiles
+3  H    height in rows
+4  …    W×H tile bytes, each added to $06FE at draw time
```

The drawer advances the source past the 2-byte pointer before reading `W`,
which is why `($8E)` lands on `W` and why the zero-page row-width `$72` reads
**32**: the town header is `D2 99 20 20` at CPU `$99D0` / file `0x259E0`, so
`($8E) = $99D2` and `$72 = $20`. **The pointer points at the width byte, not at
the tile data.** Draw any of this wrong and you will read `$D2` as a width.

The drawer writes with a **hard-coded destination stride of 32**, so it cannot
express a row wider than the nametable. Across a 14,434-frame playthrough the
width byte took the values 12, 26, 28, 30, 32 and **never exceeded 32**; only
32-tall blocks are map screens.

**How a screen is actually drawn.** Bank `$26`, `$80F5` — this is the entire
screen builder, and there is no loop:

The builder at `$80F5` (listing omitted) loads block-header immediates into `$8E/$8F`, sets the destination to `$2000` via `$8C/$8D`, `JSR $81F0` draws the block, then loads the next block's header the same way — the block address is a hard-coded immediate operand, and one draw sequence emits several blocks.

`$8E/$8F` is the source, `$8C/$8D` the destination. A screen's block address
is a **hard-coded immediate operand**, and one draw sequence emits several
blocks — the map screen plus smaller UI overlays.

**The measurement that kills the lookup-table design.** An earlier draft of this
project said: *find the location → block lookup table; every other decision
depends on it.* **There is no such table.** Across the whole 256 KB PRG:

| query | result |
|---|---|
| `LDA abs → STA $8E → LDA abs → STA $8F` | **32 sites**, 27 distinct block pointers, in banks `$24`×1, `$26`×25, `$27`×6 |
| any **indirect** load into `$8E/$8F` — `(zp),Y`, `abs,X`, `abs,Y`, `(zp,X)` | **0 of 4 forms.** The source is never table-driven |
| `LDA #imm → STA $6C` (setting the map id to a constant) | **0 sites.** The id is never assigned literally either |

The one indirect dispatch that looked promising — `AND #$1F` then `JSR $817C` at
bank `$26 $8342` — is **a PPUCTRL helper**, not a table:

The `$817C` dispatch is a small PPUCTRL helper (listing omitted): OR `$80` into `$01`, store to `$2000`, RTS.

So the mapping from map location to screen block is **compiled into the code**.
Reverse-engineering which screen is east of which one is open-ended work, and it
is **not** something to build a feature on.

### 21.9 What a widescreen feature must NOT be

- **Not a "reveal."** The PPU generates exactly 256×240. Nothing is hidden
  outside it; the rest is backdrop padding.
- **Not a reconstruction.** Do not re-expand the playfield from nametable + CHR
  + scroll. Do not accumulate frames. Do not cache anything **by camera
  position** — that is the world cache this project built, shipped and deleted:
  the camera wraps, so one column was cached at two world positions and the
  margins showed real map tiles at the wrong offset. **A margin showing real
  pixels in the wrong place is worse than a margin showing nothing**, and it is
  invisible to any gate that checks colour rather than position.
- **Not a wider continuous world built by re-expansion.** The map model (§20)
  reaches the map's own pixels without reconstructing anything, which is the
  difference.

### 21.10 Why the screen cache is not the world cache that was deleted

The deleted cache was keyed on **`camx >> 3`** — a camera-derived coordinate.
The camera wraps, so one column was cached at two world positions and the
margins showed real map tiles at the wrong offset. **This cache is keyed on
screen identity**, which is a property of the content and cannot alias. That
distinction is the whole difference between the two, and it is the first thing a
reviewer will ask about.

The cached pixels are *the machine's own output*, so they are correct in that
screen's CHR and palette by construction. **Problem 2 of §21.8 does not exist
for this design** — which is why the CHR/palette question is no longer on the
critical path.

### 21.11 The verification approach, and the order it goes in

An earlier draft prescribed a per-frame *seam gate*: reconstruct the canvas and
compare against `cyc_render_background()`, declining above 2%. **That gate has
nothing to gate in this design**, and pretending otherwise is how a plan becomes
unimplementable. A seam gate validates a reconstruction; there is none here. The
centre is the machine's own pixels copied verbatim.

What actually needs verifying, in this order:

1. **The centre is bit-identical to the unmodded game.** Copy `native`; assert it.
   The most important claim and the easiest. **MEASURED**: the centre 248
   columns of a 518-wide frame against the unmodded crop, **0 differing pixels
   of 55,056**, max per-channel difference 0.
2. **A margin is a real screen from this run.** Screenshot the machine as it
   *enters* screen Y having come from X, and separately screenshot the margin
   while standing on X after that traversal. **The two pictures of Y must be
   identical.** A real end-to-end test that needs no reference image.
   **MEASURED for one case**: the right margin at frame 2400 matches the
   machine's own picture at frame 2271 at **0.000%**. The general case is not
   yet swept.
3. **An unknown neighbour declines.** A screen with no recorded edge in the held
   direction must show backdrop, not stale pixels.
4. **The status bar does not appear in the margin.** It is pinned at world x 0
   and is not part of the adjacent screen.
5. **The feature is presentation only.** `--frame-log` on and off must be
   byte-identical; `--screenshot` must stay 256×240. 81,295,212 bytes over 600
   frames is the established baseline for the crop.
6. **The learned map does not lie.** After a long playthrough, assert that every
   recorded edge was recorded at a real cut with a direction held. A wrong edge
   puts a screen in the wrong place, which §21.9 calls the worst outcome there
   is.

**Prove the harness can see the effect first.** A negative result from a test
never watched a positive is not a negative result — check test 2 against a
*known* screen pair before believing it fails.

For the **map model** that shipped, the equivalent gates are the ones in §20:
the gate that compares the strip against the picture at the camera's own
position on every frame (§20.9), the margin's provenance measured against the
frame that drew each column (§20.4), and the extent measured at every aspect
(§20.5).

### 21.12 The two things that were measured wrongly before, and are now known

1. **"768 of 768 columns agree" was circular.** It compared the world buffer
   against the nametable in exactly the way the buffer was written, so it could
   only ever agree. It was a self-consistency check presented as a
   verification, and it is what made the broken indexing look sound.
2. **The art's pixel offset between two frames is the scroll's difference plus
   one.** The scroll is set in vblank, so a frame is drawn with the scroll the
   frame before it set, and the camera moves a pixel at a time. Any comparison
   of two frames has to search that offset (`tools/ws_overlap.py` does).

### 21.13 The two lessons from the two things this project got wrong here

Both are worth reading before writing any of this, because both look like
success:

1. **A margin that shows real pixels from the wrong place is worse than a
   margin that shows nothing.** The world cache passed every colour-based check
   and shipped real map tiles at the wrong offset, because the camera wrapped.
   Check **position**, not colour.
2. **A wrong bank offset decodes into plausible instructions.** `$F443` once
   read as `EE 28 00 00 EF 30`. Verify a disassembly across a whole routine,
   and re-derive the offset from the formula rather than from a number someone
   wrote down.

### 21.14 Reference implementations read before writing any of this

- `src/sdb_host_extras.c` in the sister Super Dodgeball Recomp repository — the host-extras
  structure, the seam gate (read it to understand what a gate is *for*, even
  though this design does not need one), and the camera-clamp bounds. Its
  `sdb_ws_in_bounds()` guard is the shape worth copying.
- `github.com/mstan/SuperMarioBrosNESRecomp` — `src/smb_ws_world.c` (isolated
  guest calls) and `src/game_widescreen.go`. The engine's
  `docs/CUSTOM_RENDERER.md` is the contract.
- `github.com/mstan/MetroidNESRecomp` — the closest sibling for HUD
  re-anchoring and off-screen retirement.

### 21.15 The mod package, and the two decisions in it that are load-bearing

**The manifest exists**: `mods/packages/crystalis.widescreen/1.0.0/manifest.toml`,
following `mods/packages/crystalis.overscan-crop/1.0.0/manifest.toml` and the
sibling's `super-dodgeball.widescreen` for the shape. Two decisions in it are
load-bearing and were taken from the sibling's mistakes:

- **Widescreen implies the crop**, so both features carry
  `exclusive_group = "display-mode"` and are mutually exclusive. The manifest
  format has no feature dependency, so a companion left as its own feature is
  enabled on its own and does nothing — which looks exactly like a feature that
  does not exist. The sibling paid for that twice.
- **The adjacent screen is an OPTION, not a second feature**, for the same
  reason.

The widths are the **cropped** ones — 394 / 518 / 790 from 222 rows — because
the engine's own modes (426 / 560 / 854) are the 240-row figures and would
silently ship 34:9 against a cropped picture. `group = "Display"`,
`exclusive_group = "display-mode"`, `default_enabled = false`.

Options — **fewer than you think, and each one needs a reason**:

| option | values | why |
|---|---|---|
| `aspect` | stock / 16:9 / 21:9 / 32:9 | The only axis that changes anything. Widths are computed from the **cropped 222 rows**, not 240: **394 / 518 / 790**. Using the stock widths against a cropped height silently ships 34:9. |

**There is no `preview` option**, and there was never a second feature: the
manifest format has no feature dependency, so a companion left as its own
feature is enabled on its own and does nothing — which looks exactly like a
feature that does not exist. The sibling project paid for that twice.

**"Stock" means the crop with no wide margins**, and it is implemented: the
compositor is not installed at all, the width goes back to 256, and the result
is the crop on its own. The label says so, because "Stock (256x240)" would be a
lie — the crop is applied whether the frame is widened or not.

Do **not** add a `hud: edges|center` option yet. The status bar is pinned at
world x 0 and lives in the native 256 columns, so it does not move; the question
only arises if the HUD is later moved out of the centre.

The host extras file is `src/crys_host_extras.c`. It already has the `present`
callback, the crop and the recorder; the compositor's own code is
`src/crys_ws.c`, added to `CMakeLists.txt` alongside it.

### 21.16 Three things that made the margin flicker, and what fixed each

Testing by playing it, not by looking at frames, found three things that all
came down to the feature switching itself off:

1. **A frame the gate declined used to pillarbox.** The engine then presented
   the stock 256-column picture for that frame — a change of width for a frame,
   which is a flash. Now a frame the gate declines has **no margin**: the canvas
   stays wide, the margins are backdrop, and the picture in the middle is the
   machine's own, exactly as on every other frame.
2. **The world was thrown away too readily.** The game redraws its screen as it
   goes, and a redraw changes a lot of the picture at once, so a bar of "half
   the columns disagree" cleared the world several times a walk — and every
   clear took the map the margin had learned with it. The bar is now "the
   picture matches NOTHING at any offset", and the world is a memory: losing it
   is worse than keeping a column that is a few frames out of date.
3. **The margin's extent was measured from the wrong place.** The margins start
   at the **view's** edges, which are 32 columns from the camera, not one.
   Measuring the run from the camera measured the view's own columns, and the
   east margin came out empty every frame while the west margin's limit was a
   single column.

After those, over the whole 3,900-frame town walk: **0 pillarboxed frames**,
the world empty on 142 of 3,900 (the door transitions, where the map really does
change), and the margin's extent steady from frame 3,360 to the end instead of
flipping between the two sides.

### 21.17 The window's size is asked for once

A capture made in the window showed the 21:9 picture **squashed** into a
248-wide window, with 81 rows of uninitialised texture memory below it.

The engine's `ensure_texture()` recreates the texture when the picture's size
changes and updates the renderer's logical size — but **the window itself is
only resized when the SETTINGS change**. So a picture that changes size is
scaled into a window of the old size, and the rows the new texture was not
written into show as whatever was in the memory.

**This is not an engine bug to patch. It is this project changing the picture's
size when it did not have to.** The sibling project asks for a **fixed width
once**, when the feature is enabled:

```c
cyc_video_set_mode(NES_VIDEO_STOCK);
cyc_video_request_width(s_ws_fixed);
```

and never touches it again. The window is therefore created at the right size
and stays there, and the engine needs no patch. This project was asking for the
width **every frame**, following the camera's pannability, which changed the
presented size mid-run.

So: the width is asked for once, when the feature is enabled; the camera's
pannability decides only whether the **margin** is painted; and the engine's
window is left alone. The whole run presents one size:

```
present: width 526 (stock), 150 composed, 0 pillarboxed, 0 native
the picture's size over the whole run: {(518, 222)} over 150 frames
```

### 21.18 The reconstruction gate, and the three things that had to be right

**This is the record of the design that was replaced, and the diagnostic it
names no longer measures what it says.** The reconstruction of the playfield
from the frame's own nametable, CHR, palette and per-line scroll, against the
machine's own background capture, was:

```bash
CRYS_WS_RECON=2600 ./build-cycle/nes_game \
  "roms/Crystalis (USA, Europe).nes" --frames 2620 \
  --input tmp/town_walk/repro.input --ram-init zeros
# crys: widescreen reconstruction vs the machine's own background:
#       188 of 61440 pixels differ
```

**The diagnostic now names the frame directly** (`CRYS_WS_RECON=<frame>`), and
what it prints is the **gate's** verdict rather than the reconstruction's:

```bash
CRYS_WS_RECON=2920 ./build-cycle/nes_game \
  "roms/Crystalis (USA, Europe).nes" --frames 2930 \
  --input tmp/town_and_outside/repro.input --ram-init zeros --mods-root build-cycle/mods
# crys: the map strip against the machine's own background: 0 of 713 pixels differ
# crys: the map holds 400 columns: 0 west of the view, 400 east
```

**713 is every cell the gate samples** (23 rows × 31 columns), and **0 of them
disagree** — the strip and the machine's own picture agree everywhere the
camera has been. It is a number that can be wrong, and it is the check that the
map position is counted right.

**0.30%** on three town frames (188 / 184 / 197 of 61,440), against the sibling
project's 2% gate. Most of the remainder is the PPU's eight-column left clip.

**That reconstruction is not in the tree any more**, and the diagnostic printed a
constant for a while after it went: `crys_ws_compositor()` returns 0 and paints
only the margins, so the line that reported the disagreement count was reporting
a constant. **A diagnostic that cannot fail is not a diagnostic**, and the one
that replaced it reports the **gate's** verdict instead — the map strip against
the machine's own background at the camera's own position, made **before** the
frame's fill so that it compares the picture against what earlier frames put in
the strip (§20.9). That number can be wrong, and it is the check that the map
position is right.

**Three things had to be right for the old reconstruction, and none of them was
obvious:**

1. **The frame, not the state.** The live accessors return the NEXT frame's
   nametable, palette and CHR at a frame boundary, because a game writes them
   in vblank. With the live ones, 34,513 of 61,440 pixels differed and NO
   combination of the tile, attribute, pattern or page conventions fixed it.
   The patched `cyc_render_frame_*` accessors are not optional for this.
2. **The page bit is wrong for the status bar.** The MMC3 IRQ handler at
   `$F443` rewrites `$2006` mid-frame, zeroing v's high bits, so the bottom
   band is drawn from page 0 while the accessor reports page 1. The two are
   told apart by their mask, and the gate judges the map rows only.
3. **The tile's column is the world column, `(wx >> 3) & 31`, not the native
   offset.** The PPU's coarse X is five bits plus the page bit, so the tile it
   fetches is always one of the nametable's OWN 32 columns.

### 21.19 What is still open, and what is not

**This list is the neighbour-screen design's.** It is kept because the
measurements are real and they are how that design was decided, and because the
questions it asked — does a screen come back with different graphics, how long
does a cut take, how many screens are there — are worth having answered even
though the feature that asked them was replaced.

**What was settled, for the design that was replaced:**

1. ~~**Cut detection.**~~ **DONE, scored, and live-validated at the time**
   (§21.3): 15% residual after a ±4 px two-axis translation search; 12/12 known
   cuts, 0/270 known pans; 1.02 ms/frame. **The C detector is not in the tree
   any more** — the map model does not look for screen changes at all.
2. ~~**Identity tolerance.**~~ **DONE** (§21.4): gap 3.00–12.00%, use **4.00%**.
   The 13.50% an earlier draft recommended was measured over a set that included
   the fades and merged five screens that are not the same screen.
3. ~~**Fades, transition bursts and the direction.**~~ **DONE** (§21.3.1): a cut with
   ≤ 3 colours is a fade; a cut that does not survive 5 frames is a transition
   stage; the direction comes from the first cut of the burst.
4. ~~**How many screens.**~~ **DONE** (§21.5): 47, 2.9 MB, 96-slot LRU cap.

**What was settled for the map model that shipped**, and it is a different set:

5. **The centre is bit-identical to the unmodded game** — **MEASURED**: the centre
   248 columns of a 518-wide frame against the unmodded crop, **0 differing
   pixels of 55,056**, max per-channel difference 0.
6. **The margin's art is the machine's own picture, at the right map column** —
   **MEASURED**: the east margin at frame 2920 is the native block's columns
   104..238 at frame 2760, and the offset the arithmetic predicts beats every
   other one at 20 of 21 candidate frames (§20.4).
7. **The gate passes on 3,898 of 3,900 frames**, and it now compares **twice as
   many** of the strip's cells as it did before §20.9's map-line fix (§20.9).
8. **The margin's extent is the map's, and it is contiguous with the picture**,
   at 16:9, 21:9 and 32:9, and it follows the camera as it walks (§20.5).
9. **The reported artefact is gone**: the east margin went from 128 of 135
   columns of a mirrored house to 0 of 135 (§20.6).

**What is still open, for the map model**, is §20.7: the map ahead is black until
the game draws it, and the vertical origin is not tracked the way the horizontal
one would be. **And one question this design raised that the map model does not
answer**: does the machine re-enter one screen with *substantially* different
graphics — a door opened, a bridge down, a flag toggled? The worst same-screen
revisit across 14,434 frames is **3.00%**, which is animation phase, so **no such
case was exercised**; the risk is **unmeasured, not absent**. The map model does
not cache screens, so it is not exposed to it — but the map's art changing under
the camera's feet would be, and that is what `crys_ws_conflicts` counts.

## 22. Another implementation, read as a model: RCRness's adaptive widescreen

**What this is.** `NJH-1001/RCRness` PR #1 — "Add experimental enhanced renderer
and adaptive widescreen", merged 2026-10-23 — adds a widescreen mode to a River
City Ransom recompilation. Its author, `mstan`, is the author of the `nesrecomp`
engine this project is built on, and the source is public and ROM-free. It is
the closest thing to this feature that exists, so it was read as a model.

**The short answer: the architecture is better, the engine half transfers
completely, and the data half does not — because its enabler is a property of
the cartridge that Crystalis does not have. Both halves were measured.**

### 22.1 What it actually does

Four things, in one file (`rcr_widescreen.c`, 440 lines).

**1. It decodes the authored world out of the ROM into a world cache.**

> The scrolling-room directory is fixed-bank C599, three bytes per room.
> C602..C704 contains seven-byte page descriptors. C230 streams twenty rows of
> tiles, C41C streams the attributes; both reference owner-ROM bank 0..3.

The cache is indexed by **absolute world x**, not by the camera:

```c
static uint32_t bg_pixel(int wx, int y, int *opaque) {
    if (wx < s_left || wx >= s_right || y<32 || y>=192) return 0xff000000u;
    int p=wx/256, tile=s_tiles[wx/8][y/8], pal=s_attributes[wx/8][y/8];
```

**So there is no counting and no aliasing**: the map's position is an index, not
a reconstruction. That is the single most important property of the design.

**2. It renders the cache in world space and lets the native picture own the
centre.**

```c
for (int y=32; y<192; y++) for (int x=8; x<256; x++) {
    int px=play_x0+x;
    if (px>=0 && px<width) out[y*width+px]=native[y*256+x];
}
```

The margins come from the decoded world; the playfield is the machine's own
picture, byte for byte. **That is the rule this project already holds** (§20.4),
independently arrived at.

**3. It gates the decode against the machine.** The decoded terrain is rendered
at the camera's own position and compared with the native picture, pixel for
pixel, and `terrain_diffs` must be 0:

```c
for (int y=32; y<192; y++) for (int x=8; x<248; x++) {
    uint32_t color=bg_pixel(s_camera+x,y,&opaque);
    s_terrain_pixels++;
    if (color!=native[y*256+x]) s_terrain_diffs++;
}
```

**This is the same gate as this project's seam gate, in a stronger form**: it
compares the *source* against the machine, not the margin against a prediction.

**4. It decodes sprites in world space too — and it widens the guest.** The
metasprite bytecode at `$ED0E` is re-implemented host-side so actors can be drawn
beyond the screen, and the guest's screen-dependent reads are intercepted at
four addresses to widen the hitbox origin, the activation test and the
replacement-spawn positions.

**So the guest is modified.** That is a real behavioural change, and the PR
carries its own bug report about it: a left-edge damage regression, and the fix
that clamps the hitbox origin at zero so the game's unsigned-subtraction borrow
cannot reject the player's own hitbox at the room's start.

**And the camera comes out of RAM**: `camera() = (g_ram[0xdc] | (g_ram[0xdd] << 8)) - g_ram[0x3b];`

### 22.2 What transfers, and it is all of the engine

The PR ships a 949-line engine patch. **It is explicitly a backport** — "the
original SMB renderer API backports (`36e02ce`, `86e0a8b`)" — into their older
fork of the engine. **This project's pinned submodule already has those APIs,
natively**, and the signatures match:

| the PR's engine call | this project's pinned engine |
|---|---|
| `ppu_renderer_set_custom_render(fn, NULL)` | `cyc_render_set_compositor(fn, user)` — `cyc_render.h:49`, **identical signature** |
| `ppu_renderer_set_sprite_suppress` | `cyc_render_sprites(...)`'s placement callback — `cyc_render.h:124` |
| `ppu_renderer_background_opaque(x,y)` | `cyc_render_capture_background` / `cyc_render_background` — `cyc_render.h:64` |
| `nes_video_set_aspect_mode(...)` | `cyc_video_set_mode(...)` — `cyc_video.h:29` |
| `nes_video_on_window_resized(w,h)` | `cyc_video_window_resized(w,h)` — `cyc_video.h:45` |
| the frame's own nametable / CHR / palette | `cyc_render_frame_nametable` / `_chr` / `_color` — `cyc_render.h:101`, which is this project's `001-frame-state-capture` |

The width table is the same too: stock 256, 16:9 426, 21:9 560, 32:9 854, plus
fit. **So the engine half of that PR is already here, and the widescreen feature
already uses it.** §21.7 recorded that; this is the confirmation.

**Three of its rules should be adopted here whatever else is decided:**

- **"The native pass remains authoritative for live door/text edits, IRQ splits
  and other transient background changes."** The decoded world is the *base*; the
  machine's live pixels win inside the playfield. This project holds this
  already, in a different way (§20.4's gate).
- **"Single-screen rooms retain their native composition; neighbouring
  nametable data is never repeated to fill those margins."** A margin must show
  the *world*, never a plausible-looking repeat. This is §21.9's rule, and it is
  worth adopting in this project's own words.
- **It labels the whole thing experimental**, in the option usage, in the
  startup message and in the docs. That label is correct, and this project's
  feature should carry it too.

### 22.3 What does not transfer, and it is the whole of the enabler

**RCR's world cache is populated from a clean ROM-side directory.** For
Crystalis there is none, and that was measured three ways, on the town's own
streamed columns (§20.6.2) and against the 256 KB PRG:

| search | result |
|---|---|
| the streamed column (30 bytes) as a contiguous run | **0 matches** — and not even a 4-byte prefix anywhere |
| the nametable's **row** (32 bytes) as a contiguous run | **0 matches** for rows 0–23 (rows 24–27 are all-`$FF`, so they match everywhere) |
| the whole 32×30 nametable as a 960-byte run | **0 matches** |
| the column at the drawer's **stride of 32**, tolerating 4 animated tiles | **0 positions** |

So **the map's tile data is not stored as plain nametable data in the ROM.** It
reaches the nametable through the `$6000` window, which the game's own routine
refills from a computed ROM pointer (§20.6.2), and the map's chunk sequence is
**compiled into the screen builder** — §18.8 already measured that there is no
table of block pointers (the longest run of distinct pointers is 3). A host-side
decoder would have to reverse that encoding from scratch.

**And the camera is not in RAM either.** RCR's `camera()` is two RAM bytes;
here the map's position has to be **counted**, and counting is where the
aliasing came from (§20.4 — the scroll's nine bits name a cylinder: a 65-tile
map, a 64-tile scroll).

**MEASURED.** Over the town's walk (211 frames, the counted `map_x` running
5..257 through 128 distinct values), **no** RAM byte, word or dword equals the
camera's world x, or the camera's world x plus any constant in ±1024, on more
than 90% of the frames. **The absolute map position has to be counted here, and
it would have to be counted even in a world-cache design.**

> **RETRACTED — see §22.10.** "The camera is not in RAM" was wrong, and the
> search was wrong with it: it looked for the camera's **raw** value and for a
> **word** equal to it, and the camera is **at `$34` and `$36`** — one byte
> each, in the game's own units, and not the counted value. **`$34` equals the
> counted `map_x` on 1,674 of 2,999 frames** and `$36` equals `map_y` on 1,633,
> differing exactly at the screen changes where the count re-anchors.
> **⇒ THE POSITION CAN BE READ, NOT COUNTED**, which removes the aliasing
> class outright, and the game's expansion can be asked for a column.

**And the guest widening is not wanted here, and is not needed.** RCR needs it
because their wide view shows *actors* beyond the screen, so the guest's
hitboxes and activation have to agree with what is visible. A Crystalis margin
that shows terrain the camera has not reached changes nothing about what the
guest believes is on screen, so the guest can stay untouched — which is a rule
this project holds (§21.9) and a rule this project's own verification depends on
(the frame log is byte-identical with the feature on and off).

### 22.4 The verdict

**The architecture is better, and the data source is the reason.** A world cache
indexed by absolute world x would remove three of this feature's four known
weaknesses at once — the staleness, the ~50% fill, and the aliasing — and would
add the map ahead, which no amount of counting can. **But the architecture alone
buys almost nothing, because all three of those weaknesses come from the source,
not the structure.** Our margin is filled from the machine's own picture; a
world cache filled from the same picture has exactly the same staleness, the
same band limitation and the same need to count.

**So what that PR is, for this project, is a specification of what a finished
feature looks like** — a world cache, a native-authoritative centre, a
pixel-for-pixel gate against the machine, and an experimental label — **and the
demonstration that the engine supports all of it.** The two things it needs that
this cartridge does not have are **a decodable world** and **an absolute
camera**, and both are now measured absent.

**The honest summary: it is a better design, it is fully supported by the engine
we already pin, and it is not a drop-in — because its enabler is a property of
the cartridge.**

### 22.5 The three ways forward

**A. Decode the map from the ROM (the PR's way).** Build a host-side decoder
for the map's encoding — the `$6000` window's source pointer, the chunk
sequence, the attributes, the per-chunk CHR and palette selection — then a
world cache indexed by absolute world x, the native picture over the centre, and
the PR's pixel-for-pixel gate. **This is the only route that gives the map
ahead and the map's full height.** It is a reverse-engineering project with a
bounded and checkable goal: the decoded cache must reproduce the native picture
pixel for pixel wherever they overlap, which is the whole visible playfield,
and that is checkable every frame.

**B. Ask the game's own decoder (the inverted route).** The game already decodes
the map into the `$6000` window and streams a column every four frames. The
engine's isolated-call facility (`cyc_mod_isolate_begin/end`, `cyc_mod_call`,
`cyc_mod_poke`) can call guest code outside the frame. If the game's refill
routine can be called with a chosen column index, then the map ahead is whatever
the game itself would draw — **no format to reverse-engineer, and it cannot be
wrong about the art.** The costs are real and named: it writes guest RAM (the
window) and switches a PRG bank, both of which must be saved and restored; the
routine's calling convention is not yet known; and it must be *proved* not to
advance anything, because the frame log's byte-identity is the guarantee that
the feature touches no guest state.

**C. Narrow the claim, and ship what is measured.** The margin shows the map
the camera has walked over, at the camera's band, as the machine's own pixels at
a counted position. That is **correct today**: the centre is byte-exact, the
gate passes 3,898 of 3,900 frames, and the reported artefact is gone (§20.6).
The claim becomes "the map behind you", the staleness and the ~50% fill are
documented rather than fixed, and the feature ships as it stands.

**What is worth doing under every option:** the two rules from §22.2 that
transfer (never repeat neighbouring data to fill a margin; label the feature
experimental), and the PR's stronger form of the gate — compare the *source*
against the machine, not the margin against a prediction.

### 22.6 The first result: the architecture is already ours

**RCRness's design is a world cache indexed by absolute world x, with the native
picture copied over the centre and the cache gated against the machine.** The
first two are already here: `src/crys_ws.c` holds the map's pixels in a
**2048×240 strip at the map's own counted positions**, with a `s_known` mask,
and the centre is byte-exact native.

**So adopting the architecture changes nothing here. Only the SOURCE differs** —
RCR fills its cache from the ROM, this project fills it from the machine's own
picture. And the source is where all four of this feature's weaknesses come
from: the staleness, the half-empty margin, the missing map ahead and the
counting. A cache filled from the same picture has the same four.

**⇒ The PR's value to this project is not its architecture. It is (1) the
confirmation that the engine supports all of it, (2) the stronger form of the
gate, and (3) the specification of what a finished feature looks like.**

### 22.7 The second result: the map's data is NOT in the ROM as plain bytes

**MEASURED, five ways**, against the town's own streamed columns (§20.6.2) and
the 256 KB PRG:

| search | result |
|---|---|
| the streamed column (30 bytes) as a contiguous run | **0 matches** — and not even a 4-byte prefix anywhere |
| the nametable's **row** (32 bytes) as a contiguous run | **0 matches** for rows 0–23 (rows 24–27 are all-`$FF` and match everywhere) |
| the whole 32×30 nametable as a 960-byte run | **0 matches** |
| the column at the drawer's **stride of 32**, tolerating 4 animated tiles | **0 positions** |
| a 25-byte column with an **unknown** tile offset, tolerating 3 mismatches | **0 positions** |

**⇒ The map's tile data is not stored as plain nametable data in the ROM.** It
is expanded by the game's own code, one column at a time, as the camera walks.
**RCRness's "decode the authored world out of a clean ROM-side directory" is
therefore not available on this cartridge**, and route A of §22.5 — a host-side
decoder — would mean re-implementing that expansion.

### 22.8 The third result: the map has NO lookahead in the machine

**MEASURED.** The `$6000` window holds **exactly one** map column — the one
being drawn. Matching every one of the window's eight 32-byte slots against
every one of the nametable's 32 columns, over the town's walk:

```
frame 2382:  slot 1 ($6020) -> nametable column 31 (0/30 differ)
             every other slot -> no nametable column at all
frame 2390:  slot 1 ($6020) -> nametable column 29 (0/30 differ)
frame 2402:  slot 1 ($6020) -> nametable column 26 (0/30 differ)
frame 2450:  slot 1 ($6020) -> nametable column 22 (0/30 differ)
```

The other slots hold text (`$6040` holds the game's own strings), code and
zeros. **⇒ The game expands a column and draws it in the same frame. There is
nothing in the machine to show the map ahead, and the map ahead can only come
from running the game's expansion for a column the camera has not reached.**

### 22.9 The map's mechanism, now fully read

**THE DRAWER** (4 KB bank `$24`, PRG `0x241F0`), read instruction by instruction:

The drawer (listing omitted) reads W then H through `($8E),Y`, advances the source by 2 to the tile data, writes each tile plus the `$06FE` offset to `$2007` with destination stride 32, and decrements the row count — so a block is `[W, H]` plus W×H plain tile bytes, row-major.

**⇒ A block is `[W, H]` followed by W×H plain tile bytes, row-major, and every
tile is ADDED to `$06FE` — the screen's tile offset — before it reaches the
nametable.** The block is self-describing: its first two bytes are its own
width and height.

**⇒ WITH W = 1 THE DRAWER WRITES A COLUMN.** The source is then H consecutive
bytes, and the destination walks down one nametable column. **That is exactly
what the game's own writes do**: at frame 2382 the nametable's column 31 changed
at **rows 5–29** — 25 rows, one column — and the values are the bytes the game
had just expanded.

**THE EXPANSION** is in the **fixed bank**, and the trace names it: at frame
1843 the window's 30 bytes were written by `$EBF4` (every other byte) and
`$EDCF`/`$EDDB` (the pairs). The routine at `$EB91` computes its source pointer
from RAM:

The expansion's pointer setup (listing omitted) derives its source pointer/index from `$34`/`$36` (masking, shifting, adding `$10`), calls the shape expansion at `$EDBA`, then queue helpers, and finally writes the blit descriptor entry at `$6200,X`.

**⇒ THE MAP'S COLUMN IS EXPANDED BY THE GAME AT `$EB91`–`$EC41`, OUT OF A
DESCRIPTION IN THE ROM, AND THE RESULT GOES INTO THE `$6000` WINDOW.** §18.2
was right that `$C67D` is the animation blitter: the trace confirms its 30
bytes go to `$201F` — across a row, not down a column — which is the water's
animation, not the map.

### 22.10 A correction: THE CAMERA IS IN RAM

**§22.3 said the camera is not in RAM. THAT IS WRONG**, and it is wrong in a
way worth recording: the search looked for a RAM word equal to the camera's
world x **or that plus a constant**, and it did find the constant case — but
the camera variable is not a word, and it is not the camera's value either.

**THE CAMERA IS AT `$34` (X) AND `$36` (Y)**, in the game's own units:

```
($34 - map_x) & 0xFF:  $00 on 1,674 of 2,999 frames
($36 - map_y) & 0xFF:  $00 on 1,633 of 2,999 frames
```

and the frames where they differ are **the screen changes**, where the counted
position re-anchors. The camera does not wrap: `$34` tracks the counted
position across the town's whole walk, including the walk to `map_x` 257.

**⇒ TWO CONSEQUENCES.** The first is that the position can be **READ** from the
game's own camera rather than counted, which removes the whole aliasing class
of bug (§20.4) — the scroll's nine bits name a cylinder, and the game's camera
does not. The second is that **the expansion can be asked for a column**,
because it reads the camera.

### 22.11 The isolated call: the safe way to ask

**The engine already provides exactly the right facility**, and its contract is
the reason this is not a violation of the project's rule that a widescreen
feature must not touch the guest (§21.9):

> Between `cyc_mod_isolate_begin()` and `cyc_mod_isolate_end()` the machine is
> a scratch copy: the mod may poke RAM and call the program's own routines with
> `cyc_mod_call()`… No clock runs meanwhile… `cyc_mod_isolate_end()` then
> restores everything the calls and pokes changed — CPU, RAM, PRG/work RAM, CHR
> RAM, PPU, APU, mapper and FDS drive state, compiled-view validity — **bit for
> bit, so the game's time line is exactly as if nothing ran.**

**MEASURED: 256 calls to `$EB91`, one per value of the camera byte, all
returned, and every one of them produced the machine's own window unchanged** —
because the town's column is uniform, so the town's column is the wrong place
to look. The next step is to find the variable that selects the column, which
is what the sweep in `src/crys_host_extras.c` (`CRYS_WS_EXPAND`) is for.

**⇒ SO THE MAP AHEAD IS REACHABLE, and it is reachable SAFELY: ask the game's
own expansion for a column, in an isolated scope, and read the window.** The
art is the game's own, so it cannot be wrong about the art; the machine is
restored bit for bit, so the guest never sees the call; and the frame log's
byte-identity is the check that it did not.

### 22.12 THE RESULT: the map ahead, from the game's own decoder

**§22.5 offered three routes. Route B — ask the game's own decoder — is now
MEASURED, and it works.**

**THE EXPANSION CAN BE CALLED.** The routine at `$EB91` is called through the
engine's isolated scope, and it reproduces the machine's own window **exactly**
— the byte-for-byte match against the game's own window is the check that the
right routine was called.

**THE CALL IS SAFE, AND THAT IS MEASURED, NOT ASSUMED.** The frame log with
256 calls in it, against a baseline run with none:

```
the frame log with the isolated calls in it: byte-identical ✓ the guest never saw the calls
```

**⇒ The map ahead is reachable, in the game's own words, without touching the
guest.** That is a strictly better answer than RCRness's: RCR re-implements the
room format in the host and can be wrong about the art; this asks the game, so
it cannot be.

**WHICH VARIABLES SELECT THE POSITION.** A sweep that pokes one zero-page
variable at a time, over all 256 of its values, and records what the expansion
produced, against an oracle built from the frame log (every row the game ever
drew, with the camera at the time):

| variable | what it is | what the sweep found |
|---|---|---|
| **`$31`** | the screen | **128 values (`$80`–`$FF`) produce a row the game drew at frames 2402–2987** — i.e. a row the game had **not drawn yet** at the moment of the call |
| **`$34`** | the camera's X, in pixels | no change over all 256 values — **the row's 32 tiles span 32 columns, so a one-pixel change changes no tile** |
| **`$36`** | the camera's Y | 4 distinct outputs; the difference is `$36`'s bit 3, which selects the attribute base (`$EC19`) |
| **`$66`** | the pointer to the source plane | **178 distinct outputs** — it is the pointer, so it selects the data |
| **`$67`** | the attribute accumulator | 40 distinct outputs |

**THE EXPANSION PRODUCES THE MAP'S ROW — 32 tiles, i.e. 32 COLUMNS.** The
window's content is byte-identical to one of the nametable's **rows** (measured:
0 of 32 differ, at `$6000` against the nametable's row 0), and `$EDBA` expands
**16 shape indices into 32 tile bytes**. **⇒ ONE CALL CAN COVER A WHOLE
MARGIN'S WIDTH.** The margin at 21:9 is 135 pixels; one call produces 256.

**AND THE SHAPE OF THE WHOLE THING IS NOW KNOWN:**

```
the margin's column C (beyond the camera)
  -> set the game's camera variables for C
  -> call $EB91 in an isolated scope
  -> read 32 tile indices out of the $6000 window
  -> render them with the map's CHR bank and palette
  -> the isolated scope ends and the machine is restored bit for bit
```

**⇒ THIS IS RCRNESS'S ARCHITECTURE WITH A BETTER SOURCE.** RCR fills its world
cache by decoding the room out of the ROM; this fills it by asking the game's
own expansion, which is the same art by construction. The world cache is
indexed by absolute world position (§22.6), the native picture still owns the
centre, and the gate is still the pixel-for-pixel comparison against the
machine.

**WHAT IS STILL MISSING, NAMED PRECISELY:**

1. **The position → (screen, column, row) mapping** in the game's own units:
   which bits of `$31` are the screen, how `$34`'s pixels relate to the map's
   columns, and what `$36`'s units are. The sweep found *which* variables
   matter; it did not yet find the *formula*.
2. **The CHR bank and the palette** the expansion's tiles need. The routine
   selects the CHR bank itself (`LDA #$0A / JSR $C418` at `$EBEA`) — and the
   isolated scope restores the mapper, so the bank has to be read **before**
   the scope ends.
3. **Rendering the expansion's tile indices into pixels.** `src/crys_recon.c`
   already renders tiles from CHR and a palette; it would need the
   expansion's CHR window and palette rather than the frame's.

**None of the three is architecture. All three are arithmetic.**

### 22.13 The expansion's structure, and what it takes to ask for the map ahead

**THE OUTPUT IS A ROW OF 16 TWO-TILE SHAPES.** The expansion produces 32 bytes
and they come in pairs — sixteen two-tile shapes, mostly repeated pairs and `$FE` padding in the town row — and the machine's own nametable rows have the same shape. **⇒ the map is built from 16 two-tile shapes per row**, and
the expansion emits the whole row.

**THE SELECTORS, MEASURED BY SWEEPING EACH BYTE OVER ALL 256 OF ITS VALUES
AND COMPARING EVERY OUTPUT AGAINST THE FRAME LOG:**

| byte | what it selects | measured |
|---|---|---|
| **`$31`** | the map's **area** | its **high bit** switches to the other area, and the sweep's outputs were **rows the game had not drawn yet** (§22.12) |
| **`$34`** | the camera's X | **no effect**: the expansion emits all 16 shapes of the row, so which shape the camera is over does not change the row |
| **`$36`** | the map's **row** | its **high nibble** selects the area and its **low nibble** the row inside it |
| **`$66`** | the source pointer | 178 distinct outputs — it is the pointer |
| **`$67`** | the attribute accumulator | 40 distinct outputs |

**AND THE GATE, AT THE GAME'S OWN VARIABLES:** the expansion's output equals one
of the machine's own nametable rows **exactly — 32 of 32 tiles** — for every
value of `$34` and for the game's own `$31`/`$36`. **⇒ THE EXPANSION IS THE
GAME'S OWN MAP ROW, AND IT IS EXACT.**

**AND THE CALLS ARE FREE.** 4,096 isolated calls added **0.4 s** to a 34.6 s
baseline: **0.076 ms a call**. The margin needs one call per map row it shows
beyond the camera — about 28 — which is ~2 ms against a ~14 ms frame.

**⇒ SO THE FEATURE IS:** one call per map row, with `$31` set to the area the
margin wants and `$36` to the row, the 32 tile indices rendered with the map's
CHR bank and palette, and the native picture still owning the centre. **The
camera's X does not enter it at all** — the expansion emits the whole row, and
the margin's columns are the row's tiles.

**WHAT IS STILL MISSING, AND IT IS SMALLER THAN IT WAS:**

1. **The attributes.** The expansion's output is tiles; the palette comes from
   the attribute table, which the expansion writes as it goes. **So the
   attributes have to be read inside the isolated scope**, before it ends.
2. **The CHR bank.** The routine selects the bank itself (`LDA #$0A / JSR $C418`
   at `$EBEA`) and the scope restores the mapper, so the bank must be read
   inside the scope too.
3. **Rendering a tile list.** `src/crys_recon.c` renders a *nametable*; this
   is a *list of 32 tile indices*. Its tile-fetch and palette-blit code is
   already written — the input shape is what differs.

**And one thing that is NOT missing and was worth checking:** the margin's
vertical extent. The map is 30 rows and the nametable is 30 rows, so **the
whole map's height is always in the nametable** — the camera does not scroll
the map vertically at all. The margin's band is the nametable's rows, and the
expansion can be asked for each of them.

### 22.14 THE MAP AHEAD, END TO END

**Every piece of the margin's data is now measured, and it all comes out of the
game's own decoder.**

**THE DATA, ALL OF IT INSIDE THE ISOLATED SCOPE:**

| what | where | how |
|---|---|---|
| the row's **32 tile indices** | `$6000`–`$601F` | `cyc_mod_peek` |
| the row's **8 attribute bytes** | **`$6080`–`$6087`** | `cyc_mod_peek` |
| the **CHR bank** the expansion selected | in effect in the scratch | `cyc_render_chr` reads the scratch's CHR |
| the **palette** | the frame's palette RAM | `cyc_render_palette` |

**THE ATTRIBUTE BYTES WERE THE LAST PIECE, and finding them was a search over
the machine's own scratch state:** the expansion writes **nothing** to the
nametable (measured: 0 bytes) and the palette is **not** a function of the tile
(measured: **19 of 52** tiles in the town appear with more than one palette), so
the margin's palette cannot come from the tiles. Searching the scratch's zero
page and its `$6000` window for the machine's own 8 attribute bytes found them
at **`$6080`**.

**THE RENDERER.** `crys_recon_tilerow()` in `src/crys_recon.c` renders a *list of
tile indices* — the expansion's output — using the live CHR and palette and the
attribute bytes, so it works inside the scope where the expansion's own CHR bank
switch is in effect.

**THE GATE, AND IT IS EXACT.** Rendered with the machine's own attributes, the
frame's CHR and the frame's palette, the expansion's row equals **the machine's
own nametable row, 2048 of 2048 pixels**.

**AND THE PROOF OF THE MAP AHEAD.** With the camera's `$31` (`$08`) and its high
bit set — the area the camera has not reached — **240 of the 256 swept rows are
rows the game drew, with attributes that match a row the game drew**:

At `$36 = 0` the swept row is one the game drew at frames 2984..2995 (camera `$31=$08 $34=202..208 $36=147`), with attributes matching that drawn row.

**The call was at frame 2400. The game drew that row at frames 2984–2995 —
584 frames later, at a camera position the camera had not yet reached.** So the
expansion, asked for the other area, produced **exactly** the map's row and
**exactly** its attributes, before the game had been there.

**⇒ THE MARGIN'S DATA IS THE GAME'S OWN, AND IT IS AVAILABLE BEFORE THE GAME
GETS THERE.** No format to reverse-engineer, no reconstruction, and the guest is
untouched: the scope restores the machine bit for bit, and the frame log with
the calls in it is byte-identical to a run without them.

### 22.15 The wiring's shape, and the one fact still open

**THE MARGIN IS BUILT ROW BY ROW, OUT OF THE GAME'S OWN DECODER.**

For each map row the margin shows:

```
  set the game's camera variables for the map's row and the area the margin wants
  call $EB91 inside an isolated scope
  read 32 tile indices from $6000 and 8 attribute bytes from $6080
  render the row (crys_recon_tilerow) -- inside the scope, so the expansion's
    own CHR bank is in effect
  place the row's tiles at the margin's columns
  the scope ends and the machine is restored bit for bit
```

**The pieces are all measured:**

| fact | measurement |
|---|---|
| `$36` **is** the map's Y | **181 of 181 frames** of the town's walk: `($36 - map_y) & 0xFF = $00` |
| `$34` is the map's X, in pixels | `($34 - map_x) & 0xFF` is `$00` on 55 frames and `$FC` on 122 — the camera's X and the count's differ by the crop's four columns, and the two agree on the frame-to-frame movement |
| `$31` carries the map's high bits | the game's `$31` is `$08` throughout the town's walk, and the area's high bit is what the margin's other side needs |
| the row's 32 tiles | equal the machine's own nametable row, **2048 of 2048 pixels** |
| the row's 8 attribute bytes | at `$6080`, and they match a row the game drew |

**⇒ THE ONE FACT STILL OPEN IS THE COLUMN PLACEMENT: which map columns the
row's 32 tiles cover.** The row is 32 tiles = 256 pixels = **one screen's
width**, and the camera's `$34` is where the picture looks at it — which is
why `$34` does not change the expansion's output. So the row is the screen's
row, and the margin's columns are at (the screen's origin + the margin's
offset).

**AND THE GATE IS THE INSTRUMENT FOR IT, not an argument.** The expansion at
the camera's own `$31`/`$34`/`$36` already equals the machine's own nametable
row **2048 of 2048 pixels** — and that comparison is what pins the placement:
the expansion's tile *i* is the map's column (the screen's origin + *i*).
The margin's placement is then checked against the machine's own picture
wherever the two overlap, which is the gate this feature already has, in its
stronger form.

**⇒ AND THE FALLBACK QUESTION, WHICH IS NOT OPTIONAL.** The proof above is for
the **town**, whose map is two screens wide. A screen with no second screen — a
dungeon, a shop, a single-screen room — has no ahead at all, and the feature
must fall back to the strip (the map behind the camera) rather than show
nothing. **That is measurable and it is the next thing to establish**: the
expansion's area for a screen with no second screen must return the screen's
own row, and the feature must notice.

**⇒ WHAT IS LEFT, THEN, IS THE WIRING AND NOTHING ELSE:** the compositor calls
the expansion per map row, renders the row, places the tiles, and the gate
checks the result against the machine. One call per map row, 0.076 ms a call,
about 28 calls a frame.

### 22.16 The placement gate, and where it stands

**THE GATE IS THE INSTRUMENT, and it does not yet read.** The expansion's row is
the map's row for a 32-column span, and the machine's own picture is the
nametable **scrolled** — so the row cannot be placed inside the picture, it can
only be compared over the overlap, and the comparison needs the scroll's fine X
(the picture shows the nametable's column *c* at the picture's column
*c*×8 − fine, at the pixel *(c*×8 + fine) & 7 within the tile).

The gate as it stands compares the rendered row against the background capture
at every horizontal offset and every picture row, with the fine X applied, and
**the best it reaches is 10 of 2048 pixels** — noise. The comparison is wrong
somewhere, and the wrongness is in the comparison, not in the data: the same
renderer, compared against the machine's own **nametable row** rather than its
picture, agrees **2048 of 2048**.

**⇒ WHAT THE NEXT STEP IS, PRECISELY:** compare the expansion's rendered row
against the machine's own nametable row — which works — and then place the
nametable row in the picture the way the PPU places it, using the scroll's
coarse X as the nametable's origin and the fine X as the shift. The gate should
then reach 2048 of 2048 and the winning offset IS the placement, with no
argument needed. **The two things it needs and does not have yet are the
nametable's origin in map coordinates (the scroll's coarse X, less the camera's
fine X) and the row's vertical origin ($36's relation to the map's row).**

**⇒ AND THE FALLBACK IS STILL UNMEASURED:** a screen with no second screen — a
dungeon, a shop, a single-screen room — has no ahead, and the feature must
fall back to the strip rather than show nothing. The expansion's area for such
a screen must return the screen's own row, and the feature must notice.

**⇒ SO THE FEATURE IS NOT WIRED YET, and the honest summary of the state is:**
the **data** is proven end to end and safe; the **placement** is one comparison
away; the **fallback** is unmeasured. None of these is architecture any more.

---

## 23. The Disassemblies: the Map Format, the True Camera, and What §22 Got Wrong

Read 2026-12-09 from two public disassemblies (facts and addresses only; no
bytes from either are reproduced here):

- `crystalis-randomizer/crystalis-disasm` — hand-annotated, operands scrubbed,
  per-location `;; Map WxH` comments. Authoritative for layout/geometry.
- `crystalisdisassembly/crystalisdisassembly` — CDL-generated, real operand
  bytes in the fixed bank. Authoritative for instruction semantics.

Both agree on the model below. It contradicts §22.12–§22.16 in four load-bearing
places, and explains the two open symptoms (the placement gate reading 10 of
2048, and the margins corrupting on vertical scrolls).

### 23.1 The geometry: a location is a grid of 256×240 screens

- One **screen** is 16×15 metatiles (16×16 px each) = 256×240 px = 32×30 PPU
  tiles, stored as 240 raw metatile-id bytes in ROM `$00000–$0FFFF`
  (256 screens; shops are 3 more at `$14000`). **No compression anywhere in the
  map path.**
- One **location** (`$6C` `CurrentLocation`) is a `W×H` grid of screens.
  `MapData[loc]` (256 pointers at ROM `$14300`) gives five words:
  Layout, Graphics, Entrances, Exits, Flags. Layout is
  `[music, W−1, H−1, animStyle, extendedFlag, screenId…]`, copied at location
  change into RAM `$6300` at stride 8, `$80`-padded. Stored dims are
  screens−1 — verified against this ROM: Leaf (`$02`, `;; Map 2x2`) stores
  `1,1` followed by its four screen ids.
- Leaf/town is therefore **2×2 screens = 512×480 px = 64×60 PPU tiles**.
  Largest locations reach 8 wide × 12 tall (Oasis Cave–Main). Interiors are
  ordinary 1×1 locations. Shops/dungeons/towns are all the same shape.
- **CHR and palette are per LOCATION, not per screen or row.** Graphics bytes
  select the tileset (`$67`), three palette indices and the two CHR banks
  (`$7F0/$7F1`); `SelectCHRRomBanks` (entry at `$F883`) applies them per frame. The upper
  CHR bank is cycled by the animation table (`$62FE` style) — the water/torch
  animation — not by position.

### 23.2 The format is plainly in the ROM — §22.7 searched the wrong layer

§22.7 searched five shapes for the map's **expanded PPU tile bytes** and found
0 matches, concluding route A (host decode) was closed. The expanded bytes are
indeed nowhere in ROM — they are computed. But one layer down everything is
plain bytes:

```
metatile(sx,sy) = PRG[screenId*0x100 + sy*16 + sx]                 // raw ids
pattern[corner] = PRG[$10000 + tileset*0x400 + corner*0x100 + metatile]
attr2bit        = PRG[$13000 + tileset*0x40 + (metatile>>2)] >> (2*(metatile&3)) & 3
```

Tileset tables at `$10000`: metatile→pattern (12 tilesets × 4 corners × 256 B),
metatile→attribute (12 × 64 B at `$13000`), flag alternatives (12 × 32 B at
`$13E00`). **The one RAM-dependent case:** metatiles `< $20` are substituted via
the flag-alternative table when that screen's flag bit is set in `$62F0` (built
at location entry from the persistent `$64C0` bitset — sealed entrances, ice
bridges). A host decode therefore needs a RAM snapshot of
`$6C, $34–$37/$3C–$3F, $62FC–$62FF, $62F0, $6300, $67, $7F0/$7F1` — all readable
through `cyc_mod_peek` — not guest execution. The Dyna screen (`$6C=$5F`)
bypasses the system entirely and must be declined explicitly.

### 23.3 `$EB91`, `$31` and the attributes — three corrections to §22

`$EB91` is `PrepareNametableStageForVerticalScrollInternal`; `$EC87` is its
horizontal twin. Both are called from MainScroll `$E90A` when the clamped
camera crosses a tile boundary, and from the full-screen redraw `$C831` at
location change.

1. **`$31` is not an area selector.** `$30/$31` are the signed camera deltas
   from `KeepPlayerInCenterOfScreenIfPossible`, clamped to ±3 px/frame, and
   zeroed by the clamp when it fires. In `$EB91`, `LDA $31 / BMI` skips the
   `INC $37`: delta ≥ 0 (moving down) fetches the screen row **below**, delta
   < 0 fetches the **current** row. Forced redraws plant `$80` as a sentinel.
   Poking `$88` in §22 therefore selected "current row instead of next row" —
   in 2-row Leaf, the other screen row, produced before the game drew it.
   The §22.14 proof is real but misnamed, and for a 1-row location there is
   no other row: the fetch lands on `$6300` padding (screen `$80`).
2. **Attributes go to `$6100`, not `$6080`.** `WriteMetatileAttributesForVerticalScroll`
   `$EDE5` (and twin `$EE31`) read-modify-write the staging buffer at `$6100`;
   `$6080` is untouched by both routines. §22.14's "$6080" reads were not the
   expansion's attributes. This is the leading candidate for why the §22.16
   placement gate, which rendered with `$6080` bytes, only reached 10 of 2048.
3. **`$C67D` is the queue flusher, not the builder.** It flushes 8 four-byte
   descriptors at `$6200` (negative count = attribute copy from `$6100`).
   Expansion happens before it, in `MapMetatilesToPatterns` `$EDBA`. The
   `$81F0` rectangle drawer is a UI/dialog block drawer, not the map path:
   map screens are drawn by 30 iterations of the vertical streamer.

### 23.4 The true camera: `$3C–$3F`, clamped, then offset by `($3A,$3B)`

- Persistent camera is **`$3C–$3F`** (signed 16-bit pixel X/Y across the
  location); `$34–$37` is the working copy during scroll calls (and generic
  object-coordinate scratch at other times); `$02–$05` is the latched copy
  actually written to `$2005`.
- **Displayed scroll ≠ camera.** After streaming, MainScroll adds a post-clamp
  offset `($3A,$3B)`: `$3A` is a saturating integrator in [−8,+1] driven by the
  delta sign, `$3B` is +8 normally, −4 for 1-tall locations, 0 for Dyna. The
  result goes to `$02–$05`. This offset — not a literal "−2 coarse" anywhere
  in code — is the mechanism behind the fine/coarse discrepancies §20 chased
  by counting.
- **Clamps** (`ClampScreenPosition` `$EA72`), with stored dims `W−1/H−1`:
  X ∈ [−8, `(W−1)*256`], Y ∈ [0, `(H−1)*240 + 40`]. Leaf check: displayed
  scroll range measured in §19.2 was [−7, 257] = clamp range [−8, 256] plus
  the +1 end of `$3A`. **These clamps are the game's own statement of the
  bounds** — the Crystalis equivalent of the sibling's clamp argument: the
  world rectangle is `[0, W*256) × [0, H*240)`, and the clamp overshoots
  (X−8, Y+40) deliberately display padding screen `$80`, which a widescreen
  feature must clip to backdrop, never show.
- Y is **modulo 240 per screen**: the displacement adders skip `$F0–$FF`
  (`CMP #$F0` / `ADC #$0F`), so `$36` never holds 240–255 and `$37` increments
  at the screen boundary. There is no 240-px vertical cylinder of world; there
  are up to 12 stacked screens. **This falsifies §20.8's model and the strip's
  modulo-240 row indexing** (`s_map_y %= 240` in `crys_ws.c`), which wraps
  different screen rows onto the same strip rows — the direct cause of the
  margins corrupting on vertical scrolls.

### 23.5 Streaming, the split, and the status bar — now fully explained

- Streaming triggers once per tile crossing per axis (`(old^new)&$F8` on the
  clamped camera). The horizontal streamer queues a 30-tile column, the
  vertical a 32-tile row, at most one queue entry per NMI. A streamed row
  spans current+neighbour screen (`$20/$21`); the `$6300` grid supplies both.
- There are **no screen transitions inside a location** — the camera pans
  continuously across the grid. Whole-screen redraws happen only at location
  changes (exits matched at `$EB09`; types in `$6D` top bits: normal, `$20`
  seamless — coords preserved, grid+NCS swap in place — warp, pit).
- The mid-frame split is two MMC3 IRQ handlers (`$F455` wrap, `$F488` status)
  dispatched via `$F443`. The wrap handler resets `v`'s vertical part to
  NT row 0 mid-frame (armed only when `scrollYLo > 52`); the status handler
  sets `v=$2B00` (NT `$2800` row 24). Both bypass `$2005` state via direct
  `$2006` writes — which is precisely why `cyc_render_line_scroll_y()` is
  polluted by the page bit below the split (§4.11.1, §20.8): the accessor
  reports live `v`, and the IRQ rewrites it. The bands are not mysterious;
  they are these two writes at known latches (~188/190).

### 23.6 The corrected design: decode the location, clip to its rectangle

```
world = decode($6C, $6300/$62F0 snapshot)   // metatile ids -> pattern ids + attr bits, per location
camX  = ($35<<8)|$34 clamped;  camY = $37*240 + $36
shown = (camX + $3A, camY + $3B)            // == $02/$04 low bytes + screen his
margin pixel = world[shown + canvasOffset] if inside [0,W*256)x[0,H*240), else backdrop
centre       = native picture verbatim
```

- Cache decoded **pattern indices + attribute bits** per location (max
  8×12 screens ≈ 92k pattern tiles — trivial), re-render pixels per frame
  from the frame's captured CHR/palette so the animated upper bank stays
  live in the margins. Rebuild only when `$6C` or `$62F0` changes.
  (As shipped in §23.8: pattern planes come from the build-time CHR cache
  with the location's own banks applied, not a per-frame capture refresh
  — see the ninth fix there.)
- ROM access without guest calls: read the MapData/layout/screen/tileset
  banks through `cyc_mod_peek` inside an isolated scope after calling the
  game's own bank-switch helpers (`$C40E` family), which restores the mapper
  bit-for-bit. (`cyc_mod_prg_data_rw` is NOT used: it disables native
  dispatch.) A read-only PRG accessor would be the cleaner upstream patch;
  the scope route works today with zero engine change.
- 1×1 locations need no fallback special case: the clip **is** the fallback.
  Margins outside the rectangle are backdrop; the padding screen is never
  decoded or shown. Decline (backdrop margins) for extended-flag/shop
  locations and Dyna until measured.
- **Gate, stronger form:** render the decoded world at the displayed scroll
  and compare against `cyc_render_background()` over the playfield (all
  bands except status/left-fill). Near-zero disagreements or the margins go
  backdrop that frame; the centre is native regardless.

### 23.7 What must be measured before any C is written

1. **DONE — clamp/camera dump** (`tools/ws_camera_state.py`, frame logs of
   `crys_town_right`, `crys_town_left`, and a headless replay of the town
   walk; 3,400/3,400/4,200 frames). Displayed − clamped == `$3A` (X) and
   `$3B` (Y) **exactly on every settled Leaf frame** — 862/862, 862/862 and
   1,877/1,877 (Y) — the only exceptions being the 24 transition frames per
   entry (17 fade frames with dims still zero, 7 entrance frames before
   `$3A/$3B` initialise). Leaf clamps measured: camX ∈ [−8, 256], camY ∈
   [0, 280] — the disassembly values to the pixel. `$3A`∈[−8,+1], `$3B`=+8 in
   play. `$62FC/$62FD` read (1,1) in Leaf, confirming stored dims are
   screens−1. **At a frame-end snapshot `$34–$37` is scratch, not the camera**
   (equals `$3C–$3F` on 3 of 1,901 frames) — host code must read `$3C–$3F`.
   (§22.10's "`$34` is the map's X" was snapshot-point dependent.)
2. **DONE — offline decoder** (`tools/ws_decode_check.py`, ROM file +
   frame-log NT): Leaf decodes with **no guest execution**; tileset formula
   `($67&$3C)>>2` verified (ts 1), corner order TL,TR,BL,BR verified (778 vs
   661/960 for the next permutation; interleaved metatile-major storage
   scores 7.7% and is ruled out). On picture-visible rows the decoded
   pattern tiles equal the machine's NT **672/672 and 576/576 (100%)** at
   frames 2631/2671, and attributes **672/672**. Every NT mismatch lies in
   stale memory cells outside the shown window (the entry redraw sweep
   walks upward from the entrance and has not reached them) — host decode
   is exact wherever the machine has drawn, and ahead of it elsewhere.
   Animation does not change tile ids in visible rows (it is CHR-bank
   pixel cycling), so a decoded margin cannot go stale the way the strip did.
   **Whole-run sweep** (`tools/ws_decode_sweep.py`, formula placement, every
   4th settled frame): Leaf via a save-state + direction-hold cover run —
   tiles **99.367%** over all NT cells, **99.976%** over the 24-row playfield
   window (128 transient cells of 529k); Leaf via the human-played town walk
   replayed headless — **98.097%** playfield-window, worst sampled frame
   48/768 (6.25%). Every mismatch cluster is a streamer transient: NT cells
   the entry sweep or the 1-entry-per-NMI queue have not yet rewritten for
   this camera (verified by tracking fixed world tiles over time: values are
   stable before/after a camera move rewrites them, and the decoded value is
   the one that persists). Coverage in that sweep: shown tile origin x∈[−1,32],
   y∈[1,36] — the full Leaf map including both clamps. **⇒ The decode is
   exact; the NT is the thing that lags. A gate comparing decode against the
   machine must tolerate ≤ ~6% transient cells (wrong-decode signatures are
   ≥19%: wrong tileset alone mismatches 182/960).**
3. **PARTIAL — flag alternatives.** Leaf shows 76 visible tiles from
   metatiles `< $20`, all matching without substitution (their `$62F0` bits
   are clear). No recorded vector reaches a sealed cave (the playthrough
   visits locations 0/1/2 only), so the substitution path itself still
   needs a played cave capture. Design must snapshot `$62F0` and apply the
   alternative table; treat locations with any set flag bit as
   gate-checked, not trusted blind.
4. **MOOT for the decode design** (`$6100` vs `$6080`): the disassembly puts
   attribute staging at `$6100`. Only revisit if the guest-call route is
   ever revived; §22.14's `$6080` claim should be treated as unverified.
5. **PARTIAL — CHR banks.** Leaf's Graphics bytes read chr banks `$0C/$00`
   from the record; the pixel render path itself is already proven by the
   reconstruction (0.31%, §19.4). Per-location pattern-id → CHR offset
   mapping gets exercised by the implementation gate, location by location.

**⇒ THE FEATURE IS AN ARCHITECTURE AGAIN — but now a small, measured one.**
Route A (§22.5) is open; the format is plain bytes; the camera is absolute;
the bounds are the game's clamps; and the fallback is a clip rectangle.
§22.12–§22.16's guest-call wiring, the `$31` "area" model, the `$6080`
attributes and the counted-position strip are superseded by this section.
Items 1–2 above have now landed (measured 2026-12-09): the camera is
absolute at `$3C–$3F` plus `($3A,$3B)`, and the format decodes exactly.
`AGENTS.md`'s §20-derived rules (count never read; modulo-240 vertical;
`$31` as area) are therefore due for correction to §23's model.

### 23.8 Implemented: the decode compositor, and its verification

`src/crys_ws.c` now implements §23.6 (replacing the §20 strip):

- Per frame at frame-end: snapshot `$6C`, the `$07D8–$07DB` latch (the scroll
  the just-drawn picture used — **not** `$02–$05`, which by then usually
  holds the next frame's scroll: measured 141 of 869 Leaf frames still
  lagging in `$07D8`), and the `$62F0` flag bytes. Rebuild the location
  cache when location or flags change: ROM reads (MapData `$8300` table,
  layout/graphics, tileset corners/attributes/alternatives, screen blocks)
  inside one isolated scope via the game's `$C40E` bank helper, then
  flag-substitution and pattern/attribute grid construction host-side.
  Declined: extended-flag (shop) locations, Dyna `$5F`.
- Gate: decoded tiles+attributes vs the frame's captured NT over the
  24-row playfield window at the displayed scroll; declines above 15%
  mismatched cells (young locations paint through the entry sweep —
  see the fifth fix below, which superseded the age term and the
  original 10% threshold).
- Compositor: margins are decoded pixels at `shown + offset`, plain
  `shownY + y` (the within-screen modulo and west +8 correction below were
  both removed by later fixes in this section), clipped to the location
  rectangle; rendered from the build-time CHR cache with the frame's
  captured palette. Centre remains the caller's native copy.

**Measured on the shipped build** (town_right walk, 3,400 frames; town
walk replay, 4,200 frames):

| check | result |
|---|---|
| frame log, feature on vs off | **byte-identical** (three pairs of runs, incl. after fixes) |
| native coverage / cycles | 100.0% / 29,780·frame⁻¹ both runs |
| gate, settled Leaf frames | **846/846 ok**; typical 8/768 bad, worst 60/768 (7.8%) |
| presented centre vs stock crop | **55,056/55,056 px exact** at f2600/2800/3000/3200 (town_right) and f2400–3600 incl. UP/DOWN holds (town walk) |
| 1×1 / pre-Leaf presented frames | margins pure backdrop (0.0% art) |
| vertical holds | margins full both sides during UP/DOWN (f2900: west 82%, east 64%) |

Two implementation traps worth recording: the MapData pointer table is at
file `$14300` = CPU `$8300` in bank 5 (reading `$8000` reads shop-screen
data — zeros — and the build silently produces garbage locations); and
layout screen-ids must be read while bank 5 is still mapped, before any
bank switch (they are bank-5 addresses). Both were found by the gate
reading ~99% bad, which is what the gate is for.

**A THIRD BUG, FOUND FROM A WINDOWED CAPTURE (2026-12-09).** The compositor
computed world Y as `hi*240 + ((lo+y) % 240)` — modulo within the current
screen. When the picture's rows cross a screen boundary the world continues
into the NEXT screen (the NT is cyclic; the streamer writes the entering
row into NT row 0), so the formula repeated the current screen's top rows
in the picture's upper rows: on every vertical move past `lo+y >= 240` the
margins reverted to bottom-of-town art, and only looked right again in
camera lanes where `lo` was small. The gate could not see it (it compares
NT cells, whose cyclic assignment the formula matched). Fixed to plain
`shownY + y`, clipped to the rectangle. The same capture showed the
40-frame location-age gate term delaying correct margins after a state
load (whose NT is complete); the term is removed — entry redraws decline
on mismatch fraction by themselves (measured: 24 declined Leaf frames on
the town walk = 17 fade frames with no cells + entry-sweep frames at
88–100% mismatch; 862/886 ok). Centre pixel-exactness and frame-log
byte-identity re-verified after the fix; margins verified continuous at
vertical-move frames (town walk f2900/f3100) by eye and by seam metrics.

**A FOURTH BUG, SAME CAPTURE SERIES: the map-line test excluded the
post-wrap band.** `crys_ws_is_map_line` required the accessor's scroll X to
equal line 0's. Below the IRQ wrap seam the handler has zeroed v's page
bit, so the accessor reports sx differing by 256 (257 vs 1 on town frames)
— but the pages alias, and the content is the same world continuation
(§23.5). The exclusion was carried over from the strip, where it cost only
coverage; with decode it left whole bands of margin backdrop whenever
`scrollYLo > 52`, toggling as the seam swept through the playfield on
vertical moves (lower-left margin flickering at f3627→3647, margins
dropping at f3927/f4037/f4217 in the capture; upper-left-only margins on
organic town entry at f2657, filling in as vertical movement brought
`lo ≤ 52` and disarmed the wrap). The gate could not see it either (it
compares NT cells by world tile, band-blind). **Fix: every playfield row
(`y < 192`) is a map line; the status band stays excluded.** Verified:
town-walk presented frames change only in the previously-excluded bands
(west rows 44–187 at f2400, 90–187 at f3200; centre unchanged everywhere);
gate declines on that walk are exactly the 24 fade/entry frames
(1,876/1,901 ok); a save-state load shows full margins 7 frames in.
**Lesson, again: an accessor's page bit is not a world statement.**

**A FIFTH BUG, SAME CAPTURE (play3): the pannable latch and the entry
gate.** After an F9 state load into a stationary camera, the left margin
stayed backdrop for 40+ frames (measured west-margin art 0.5% at load+9,
0.0% at +19..+39, vs 58% on organic re-entry): `crys_ws_paint` required
`crys_ws_pannable()`, which only latches after a ±16px scroll drift — a
loaded stationary camera never drifts. And at location exits/entries
(north out of Leaf, north back in) the margins flickered off: the gate
declined the ~24 entry-sweep frames (NT mid-sweep, mismatch to 100%) and
single settled frames at 10.03% against the 10% threshold. Fixes:
pannability no longer gates (decode+clip+gate subsume it — title screens
still decline on mismatch at age ≥40, measured 1,943/1,983 loc-0 frames
declined); young locations paint through the sweep (decode is final art,
faded via the captured palette); threshold 10% → 15% (wrong-decode
signatures are ≥19% at best alignment, far more at formula alignment).
After: Leaf declines **0/1,901** on the town walk; entry transition is
black-frame → full picture with margins; margins present from the first
frame after a headless state load. Frame-log byte-identity re-verified.

**A SIXTH BUG, FOUND NEXT CAPTURE: painting through transitions drew
garbage.** The young-location exception paints the new location's decode
from the moment `$6C` flips — but the flip happens at the exit trigger,
*before* fade-out, while `$62FC/$62FD` dims, `$7F0/$7F1` CHR banks and the
`$07D8` latch still belong to the old location until `ChangeLocation`
runs. New tiles through old CHR banks at the old scroll read as repeated
padding-screen textures in the margins at full brightness (capture
f2692 leaving Leaf; speckled corners f2802 re-entering). Two-part fix:
**(a)** the cache flip is gated on the machine's `$62FC/$62FD` matching
the new layout — until `ChangeLocation` loads them, the previous
location's cache keeps painting (the centre is still that location,
fading); **(b)** margin pattern planes are rendered inside an isolated
scope after calling the game's own `SelectCHRRomBanks` (entry at
`$F883`), so the
patterns always come through the current location's banks ($7F0/$7F1 are
loaded by `ChangeLocation` before the sweep), while the palette stays on
the frame capture so margins fade with the centre. Verified on the
organic Leaf entry (town_right f2520 old location fading with correct
margins → f2540 black → f2550 new location faded in sync, correct art →
f2570 full): no garbage frames, Leaf gate declines still 0/1,901,
frame log byte-identical with the scoped compositor active.

> **CORRECTION (same day, later capture): the scoped-CHR half of that fix
> was itself wrong and has been removed.** A diagnostic comparing scoped
> reads against the frame capture (8.7M differing pattern bytes in a
> windowed run) showed the isolated-scope bank application never lands:
> probe bytes at `$0FC0` are identical before/after the call in both
> hosts, and read bank 14/15 data where the ROM's correct mapping
> (1K bank 1 via reg1, `$7F1=0`) and the frame capture agree (FF/00).
> The live mapping at present time holds the status-band leftover banks
> (the HUD handler switches CHR mid-frame; the next NMI restores), and
> `$F883`'s writes inside a scope do not change the `chr_off` table
> `cyc_render_chr` reads. Margins rendered through that path used
> wrong-bank patterns for some tiles (a door tile reading as wall at
> the margin/stripe boundary — the reported half-door). **Margins now
> render pattern planes from the frame capture only** (line-0 capture,
> after the game's own NMI bank application — correct in steady state
> and, with the dims-gated flip, through transitions). Temporal margin
> residuals in per-frame present runs are zero in both hosts after the
> change. (Entry-point note, verified against the annotated
> disassembly: `SelectCHRRomBanks` is entered at `$F883`; `$F893` is a
> mid-routine store. Earlier drafts of this section said `$F893`.)

**A SEVENTH FIX, FROM THE SAME CAPTURE SERIES: the left-fill stripe.**
Native columns 0–7 are the PPU's left-fill fetch; during horizontal
scrolls they show the entering NT column mid-stream and flicker
colours (bright red bars reported; visible in stock 4:3 too). In the
wide canvas they sat between the west margin and the art, duplicating
the margin's last eight decoded columns with flickering native ones
(measured headless: up to 85% of stripe pixels disagreeing with the
decode on pan frames, median 234/1776). Modernized in the widescreen
path only: the compositor paints the decoded world over native cols
0–7 (`wx = shownX + off`, no +8 correction, no duplicated seam
columns) and the caller copies only native cols 8–255. Centre
presented[135:383] remains pixel-exact vs stock[8:256]; at the worst
flicker frame the margin|stripe seam drops 66.1 → 0.0 and 85% of
stripe pixels change (exactly the flicker population). Declined
frames keep the stock fill stripe.

**EIGHTH FIX, FROM THE NEXT CAPTURE: the entering-edge art columns.**
The same streamer lag shows at the first/last ART columns (native
8–15 leftward, 248–255 rightward): the entering NT column is written a
frame late, so the edge column flashes the previous cycle's tiles
(roof/ground colours swapping) for 1–2 frames per tile crossing —
visible in stock 4:3 too. Fixed inside the widescreen mod as the
`redraw_edges` option (default on; `CRYS_REDRAW_EDGES=off` /
`CRYS_MODS=widescreen` with the option off): the gate comparison flags
each edge column separately when its decoded tiles disagree with the
NT, and only then is that edge painted from the decode — the centre
stays bit-exact machine pixels on every non-transient frame. Measured
(A/B present-out, per-frame): leftward pan diffs appear on 102/301
frames, left edge only (right edge 0), status band and centre 0;
rightward pan symmetric (right edge dominates, left near-quiet).
Unconditional painting was measured first and rejected: it changed
edge pixels on 294/301 pan frames (mostly status-band leakage, since
fixed) — conditional is the clean form. Frame log byte-identical.

> **REVISED (same day): unconditional won.** The conditional form's
> gate detection misses cases the picture shows (learn-time NT capture
> vs fetch timing), and the user-visible artifact is precisely those
> missed edge pixels being eaten on pan frames. The shipped form now
> paints both edge bands (16px each side) from the decode whenever
> `redraw_edges` is on and the gate accepts the frame — no per-frame
> detection. Steady-state decode is pixel-identical to native there
> (measured: centre/status diffs zero; edge diffs confined to the
> bands on pan frames), so unconditional painting changes only
> transient pixels. Per-edge dirty flags are still computed for
> diagnostics but no longer gate the paint ranges. (Superseded in
> part by the ninth fix below: per-column gate flags now gate the
> lag repaint; the unconditional edge bands remain.)

**Refinement, same capture: the repainted width is two tile columns.**
The first cut repainted one column (8px) and split a door/roof across
the boundary: the lag is not only tile ids — the game's attribute
staging (`$6100`/`$EE31`) also lags, sustained for ~10 frames at a
stationary camera on some slots (measured: metatile `$5B` NT quadrant
attr 1 vs tileset-table 0 at world tile (19,20), picture indices
15/25 proving the machine rendered with the stale quadrant). Painting
one column decode-correct next to native stale-quadrant pixels seams
exactly there (half a door the wrong colour). The dirty edge now
repaints a full attribute-byte width (16px: native cols 8–23 left,
240–255 right), so no seam can form inside a palette quadrant;
measured at the worst frame (town_right f2765) the native split
(green-yellow | red at col 143) becomes uniform. Diffs vs redraw-off
stay confined to the edge bands on dirty frames only.

**NINTH FIX: repaint is per tile column, gate-detected; three protections.**
The fixed two-column bands cannot cover diagonal movement: the streamer
flushes one queue entry per NMI, so the NT lags several columns deep
(measured headless on the recorded vector + slot state: a whole
house absent from the NT for ~4 frames while its columns were still
queued; the independent ROM-decode predictor showed it present). The
gate now marks every tile column whose NT tile or attribute disagrees
with the decode (`s_col_dirty[32]`) and those columns are
decode-painted however deep they run; the unconditional two-column
edge repaint remains under `redraw_edges` for the sustained
attribute-staging lag above. Three measured defects of the
unconditional form were fixed along the way, each found by the
steady-state test the earlier text claimed but had not run at a
stationary camera:

- *Sprite erasure.* Band repaint painted background over sprites in
  cols 8–23 / 240–255 every frame (~200 px/frame at a stationary
  camera). The compositor now builds a sprite-coverage mask from the
  frame's OAM (`cyc_render_oam`) and frame CHR, and masked pixels
  keep the machine's composite (`crys_ws_keep_native`).
- *Outside the rectangle.* Over native cols the compositor painted
  backdrop where the world pixel fell outside `[0,W*256)x[0,H*240)`,
  replacing the machine's cyclic-NT art (col 255 differed on 187 rows
  at a stationary camera). Native cols outside the rectangle now keep
  the machine's pixels; backdrop remains only in margins/stripe.
- *The last map row.* Stock renders picture row 191 (tile `$37` row 7
  measured: green) from status-band CHR banks — the scanline IRQ
  switches banks a line early (bank 13 tile `$37` row 7 is v=0;
  location bank 12 is v=1, orange). The decode cannot reproduce that
  row from location banks, so the last map row is never repainted.

Pattern planes come solely from the build-time capture with the
location's own banks applied. A per-frame refresh from the frame
capture (line 0) was tried and removed the same day: at some scroll
phases the line-0 capture holds wrong banks (mid-frame split), and
copying it in ate the door tile for f2617–2627 in a live windowed
session while the margin west of the seam stayed correct — the
build cache was fine there. (Frame bytes for door tile `$15` happen
to equal the cache on the phases probed first; the
live capture proved that does not hold across the whole crossing.)
With the refresh removed: stationary centre diffs remain 0/300
frames, the crossing door is formed at every frame headless and in
windowed replay, and the frame log stays byte-identical.

> **CORRECTION (same day, live capture): the door eating was the
> overscan crop's hole, not the refresh.** The presented picture was
> deleting canvas cols 73–80 (native cols 0–7) — eight columns of
> *decoded world* (the stripe paint) — because the canvas was
> allocated presented+8 for the crop to take the native fill columns
> out of its middle. That deletion is a moving 8px slice of world at
> the seam: a door crossing it lost its middle progressively (formed
> west of the hole, eaten inside it, formed east of it), and the
> window/wall art east of the hole butted directly against the art
> west of it, reading as an offset. Measured on the recorded vector +
> slot: door formed at f2609 (hole east of it), smallest at f2613
> (hole through it), full at f2642 (hole west of it). Fix: with a
> wide aspect chosen, the presented picture keeps cols 0–7
> (`l = 0` in `crys_present`, on gate-declined frames too so the
> width never flips) and the canvas is the presented width, not
> presented+8. The refresh removal above stands on its own
> measurement but was not this bug; the sprite mask and per-column
> repaint are likewise unaffected. Verified after the fix: door
> formed at every frame f2600–2650 headless and in windowed replay,
> redraw-off margins painted (the margin paint no longer depends on
> the redraw flag), steady centre still 0/300 frames, frame log
> byte-identical.
>
> **The following seam (f2590) was SDL scaling, not the latch.**
> One door line distorted for one frame as the camera carried it
> across a fixed screen column (x≈197 of a 393px window showing a
> 394px picture). The session's own wslog shows shownX perfectly
> regular through that frame (205→203→201, bad flat), and headless
> presentation at the same shownX is clean — the latch-race theory
> this paragraph first carried does not survive that log. The cause:
> `IntegerScale = 0` in the capture config forced fractional
> stretching, and the engine falls back to fractional fit whenever
> the drawable is smaller than the texture (393 < 394 here: window
> manager sizing). Center-aligned nearest sampling of 394→393 drops
> exactly one source column (196), so art crossing that screen
> column shears by 1px for a few frames — a seam that follows the
> *content* through a fixed screen position. Fix: `IntegerScale = 1`
> in `play_record.sh`'s pinned config (exact integer scaling
> whenever the window fits the texture; `CRYS_SCALE=2` makes it fit
> regardless of WM rounding). Verified: scale-2 windowed replay has
> zero shear frames by consecutive-frame shift measurement; scale-1
> xvfb shots stay exact 394×222. The latch fallback in
> `crys_ws_learn` (previous working copy when the latch disagrees
> with the 299/299 invariant) is retained as a guard — identity
> whenever the invariant holds — but it was not this bug.

**Status-band margins (later addition).** The status rows (y ≥ 192) now
paint the decoded world beside the status bar (`wy = shownY + y`, clipped
to the rectangle) instead of backdrop, so the HUD sits in a continuing
landscape. Native cols in the status band stay the machine's own (the
host copy already forced that); the paint is margin+stripe only. Canvas
rows 224–225 stay solid black in the margins: the `ws_*` tools read the
presented frame's second-from-bottom-left pixel as their backdrop
reference, and it must stay the same colour as every other
outside-rectangle area. Outside the rectangle everywhere (margins,
stripe, gate-declined frames) is solid black, not palette entry 0 —
entry 0 is per-location (green in town, brown elsewhere), so backdrop
colour there read as a coloured frame edge. Verified: predictor agrees
everywhere except the ty37 sprite row, anchor pixel is solid black,
windowed replay shows the world beside the status bar.

**Margin sprites (later addition).** Actors are drawn into the margins from
read-only captures at `DrawMetasprite`'s per-part loop tops (`$8331`
normal, `$8380` mirrored; bank `$0E` at `$8000` — the sibling project's
hook-before-the-cull design, transplanted). The game computes each part's
16-bit screen X (`$12` + signed dx; callers pre-cull whole objects, the
per-part ROR/EOR test at `$8337` handles edge parts) and throws away
whatever falls outside [0,255]. The hooks (content-keyed sites in
`game.toml`, callbacks return 0) capture part quad + object screen pos +
working scroll per part, freeze the world anchor at emission, and the
compositor paints a snapshot of keyed persistent records taken at the
previous learn plus any part first captured this learn (emission
during frame F builds the OAM drawn in F+1, and objects emit on their
own cadence, so per-frame lists flicker them in and out of the margins
— measured on a live capture (earlier capture): an NPC present one frame, gone
the next; corrected in the live-capture re-run below — a previous-only paint
made a newly emitting NPC (the green girl, first captured at F401 as
the camera panned left into her) appear one frame late, and sprite
pixels landed in the machine-visible native columns; records keyed by (object,
sub-draw, part offset) — object
pinned by an entry hook at `$8268` — persist across emission gaps
(age-pruned after 8 frames), and records sharing (object, part offset)
from different sub-draws are deduped at paint by capture stamp (the sub
counter flips when the second-metasprite path runs on some frames only;
painting both doubled actors at two anchors' distance — measured on a live capture:
slight double, then black gaps, then gone). Anchor math is exact per
branch (normal: `$12 + dx`; mirrored: `$12 - 1 - dx - 8` — measured
against live OAM over 5,126 matched parts, zero error on both branches,
after an earlier shared-bias version read a constant −1 on all 487
delta votes). Parts the machine painted are overwritten by the native
copy afterwards, so no ownership test is needed; behind-background parts
clip against the decoded background. Verified: town NPC in the west
margin and straddling the seam as one continuous figure, present on
every frame of the crossing, anchor error zero on all matched parts
(headless + windowed), frame log byte-identical (hooks are read-only),
centre unchanged. Object-specific emitters outside `DrawMetasprite`
(projectiles, HUD pieces in other banks) are not captured.

> **CORRECTION (live-capture re-run, same capture series): paint timing and
> the viewport clip.** Two defects in the paragraph above, both
> reproduced headless from the capture's own load-state + vector
> (wslog identical frame-for-frame) and fixed: (1) **spawn latency** —
> a previous-snapshot-only paint shows a newly emitting object one
> frame late (the green girl in the far upper-left margin, first
> captured at F401 as the camera panned left into her: absent from
> the F401 picture, present at F402). Existing parts keep their
> previous-frame values (pose consistency with the machine's copy);
> parts with no previous (object, offset) record paint immediately.
> (2) **Inside the machine-visible columns** — sprite pixels landed
> in native cols 8–255, where the machine owns the picture. Margin
> sprites now paint in the margins and the revealed stripe
> (cols 0–7, the PPUMASK-clipped band stock shows as backdrop),
> never in cols 8–255, at every aspect; visibility is a function of
> canvas width alone (16:9/21:9/32:9 verified). **First cut of this
> fix clipped cols 0–255 and was wrong**: cols 0–7 became a dead
> zone (machine clips them, margin skipped them) that a straddling
> character vanished into for the crossing — measured on the live capture
> re-run: appearing, half black (dark decode tiles showing where
> her stripe half belonged), less visible, then whole at cols ≥8.
> Stripe completion (the sibling model's band rule) closes it:
> continuous from margin through stripe to the machine's own cols.
> Measured after the fix over the full live capture and live-capture replays:
> sprite-off A/B differs by **0 pixels in cols 8–255** on every
> frame (thousands of sprite pixels in margin+stripe); frame log
> mod-on vs mod-off byte-identical; windowed replay shows her
> continuous from the emission frame.
>
> **CORRECTION 2 (live capture, same series): never-emitted objects are
> synthesised from their records.** The woman in red at world
> x~240 is inside the wide canvas from entry (shown_x 257) but the
> game does not emit her — zero captures, zero OAM entries — until
> the pan brings her into activation range ~157 frames later, so
> emission capture alone cannot show her at entry no matter the
> paint timing. The compositor now also synthesises parts for
> objects with no captured record this location: metasprite quads
> decoded from ROM by replicating `DrawMetasprite`'s selection
> arithmetic (table by id bit 7 after the `$360` direction add,
> version from `$4E0` step, pattern adjust `$320` + bit5 `$40`,
> mirrored flip set, second metasprite via `$580`), placed from
> the live record world position (`$70/$90`, `$B0/$D0`) every
> learn — the sibling model's record-driven placement. Verified
> quad-for-quad against her first emission (table 1, version 0,
> all six parts), continuous in the margin from entry through
> the captured handoff, 0 sprite pixels in cols 8–255 on both
> live capture and recorded vectors, frame log byte-identical (the decode
> runs in an isolated scope).
>
> **CORRECTION 3 (live capture): the caller's Y borrow.** Placement from
> the world record alone put synthesised objects 16px low whenever
> `recYlo < shownylo`, jumping at the captured handoff (measured
> live capture: the red woman's feet at y124 → y108 between the synth and
> captured frames). Measured over 1,390 emissions: the caller's
> screen-Y derivation drops an extra 16 exactly in the low-byte
> borrow cases (711/711), never otherwise, and X has no such
> quirk. Synthesis replicates it (`wy = recY + dy - 16` on borrow);
> her hair-top/bottom are constant across the handoff after the
> fix (y89/108, frames 2570–2585). The borrow must be evaluated
> against the **working** scroll bytes ($04/$05 at learn — what
> the next emission's caller will subtract), not the latch: with
> the latch the toggle lands frames early/late while the camera
> moves in Y, and synthesised objects jump 16px at each crossing
> (measured on a live capture: wolf up at 3311, down at 3405). With the
> working bytes the synth toggle coincides with the game's own.
> The dialog discriminator itself went through two forms: changed
> cells only (/dialog eaten from its second frame on, when its
> cells stopped changing), then mismatch-age (flapped: UI cells
> reset their age and became repaintable again in cycles). Final
> form is stateless: a mismatch is streamer-late only if its NT
> tile equals the decode tile one screen-width behind/ahead (the
> previous occupant of the slot); dialog tiles match nowhere and
> decline the frame outright. Dialog boxes verified intact on
> the recorded vector replay (full width, all lines, from the
> opening frame through 60+ frames); every-10th-frame seam scan
> of that replay clean (median seam-discontinuity ratio 1.21).
>
> **CORRECTION 5 (live capture dialog, measured against mod-off): the
> dialog is bank-switched content.** The box sits in the same NT
> tiles (gate bad stays ~14/768 — tile indices match the decode);
> the game switches CHR banks for its band, so band repaint with
> location-bank patterns eats the box edges while the tile gate
> sees nothing. Paint-time exemption: a pixel whose NT tile
> matches the decode but whose rendered colour differs from the
> frame's own background capture is bank-switched content and is
> never repainted (keep_native likewise). Dialog centre diff vs
> stock: 2,155px → 0. The changed-cell/stale classification alone
> was insufficient because the dialog never changes NT tiles at
> all after opening.
>
> **CORRECTION 6 (live capture seam regression): pattern-value test.**
> The pixel-diff exemption also exempted attribute-lag pixels
> (tile matches, palette quadrant stale): v equal, colour differs
> — exactly the cells edge-band repaint exists to fix, and the
> miscoloured seam returned at the west edge (frame 3178).
> Refined: exempt only when the pattern *values* differ across
> the tile row (bank-switched pattern), or when the divergence
> persists past attribute lag's flush window (per-slot age > 12;
> dialog solid-fill rows whose patterns coincide still exempt
> after ~12 frames). Dialog centre diff vs stock after refinement:
> 109px, all in the top leftover band (y0–9, pre-existing);
> attr-lag repaint verified active in band columns. Paint dedupe
> also keyed by sub-draw (live capture: a slime's right part eaten frame
> by frame -- second-metasprite parts share part offsets at a
> different anchor, and newest-stamp dedupe across subs dropped
> the first metasprite's part). UI marks
> persist while the cell keeps mismatching (dialog cells are
> marked from their opening frame and stay marked; a mark clears
> on match or when the cell becomes stale-classified), and the
> paint skip applies only in native cols >= 8 -- an earlier
> staging/flag write on an exiting tile otherwise black-barred
> the west margin (frame 2816, tile (32,16)). Final form:
> per-tile-row verdict (pattern values mismatch across the row,
> or >=1 value mismatch with >=6 colour diffs for solid fills)
> plus per-slot persistence age > 12 for coincident-pattern rows;
> a page-flip test was tried and removed (it fired on natural
> wrap-seam lines, not dialog). Dialog centre diff vs stock on
> the recorded vector: 109px (top leftover band only) by +29
> frames, ~220px in the first 1–2 opening frames.
>
> **CORRECTION 7 (live capture margin flicker): gate on UI cells only.**
> The 15% total-mismatch threshold flashed the margins off
> during diagonal pans (streamer lag spikes to 15.4% measured).
> The settled gate now counts only UI-classified cells (changed
> or non-stale mismatches): streamer-late cells are already
> classified and excluded, dialog/UI still declines at >32, and
> a wrong decode still mismatches as UI everywhere. Replay of
> the recorded vector: zero black-margin frames in 1,402.
>
> **CORRECTION 8 (live capture: top entering row + sprite-paint survival).**
> Three transient artefacts, each reproduced headless mod-on vs
> mod-off on the capture's own vector. (a) **Top bar**: after a
> 240px screen-boundary crossing the top tile row renders from
> status-band CHR banks for ~3 frames (white/blue bar at canvas
> y0-3, live capture 3077-3079; in stock replay too, 806 white px at the
> worst frame) while the gate sees bad=4/768 because the NT tiles
> match -- the bank-switch exemption preserved the contamination.
> The top gate row now repaints like the side bands (redraw_edges)
> with the bank exemption bypassed there; steady state is unchanged
> (decode==native). The first art column is NOT exempted
> (dialog box left border sits at off 12-15; exempting rel1 repainted
> decode over it, dialog diff 109 -> 662px on the live-capture replay --
> tried and reverted). (b) **Sprite paint in clean centre columns
> was erased by the host's native copy** (the copy overwrote every
> non-dirty tile column unconditionally), so a culled part in
> rel3-29 flashed with the dirty-column cadence (live capture: eyeball
> parts visible only on frames 2901/2905/2909). The compositor now
> records painted pixels (s_spr_painted) and the host copy preserves
> them unless keep_native wins (machine sprite / UI / bank content)
> -- parts show continuously (eyeball template hits 63 consecutive
> replay frames, was 0). Dialog intact (159px centre diff, 108 of
> it the known top-band residual); frame logs byte-identical.
>
> **CORRECTION 9 (live capture: supersession, synth centre, latch scoring).**
> (a) **Stale animation parts**: records persisted across re-emissions,
> so a previous animation's not-re-emitted part painted alongside the
> new one (player sub0 sword/arm through animation B, frames
> 2622-2627, until age-out). At learn, an object that captured
> anything this frame (age==1) drops its older records -- concurrent
> sub-draws captured the same frame survive together, cadence gaps
> (nothing captured) keep everything. Arm-region centre diff on the
> live-capture replay: baseline noise only (was the floating hand). (b)
> **Synthesised parts paint only outside native cols 8-255** (margins
> + stripe): inside the viewport the machine is authoritative, and
> never-emitted records there include inactive spawn slots -- six
> static eyeball records (ids 235/236) around town (198,77) etc.,
> dead centre of the native picture at shown (129,31), never emitted
> in 2,302 replay frames, previously painted over the roof once
> sprite paint survived the host copy. Centre eyeball template
> match now 0; margin synthesis (red woman, wolves) unchanged. (c)
> **Latch pick scored by pixel agreement**: the value rules cannot
> separate a torn latch within 4px of prev from a torn stored-prev
> (live capture's 1px margin vs f2900/f3058 every sprite doubled
> for one frame plus the stripe shear -- both live-only, absent
> headless). Candidates (rule pick, prev working, raw latch) are
> scored decode-vs-background over the playfield window; a clear
> winner (>total/7) overrides the rule pick, ties keep it. Dialog
> centre diff back to the 109px baseline; frame logs identical.
>
> **CORRECTION 10 (live capture: synth candidacy by $340; dialog solid-fill).**
> (a) The blanket synth-centre restriction of CORRECTION 9 cut a
> legit never-emitted NPC in half at off256 as she crossed into the
> native picture (live capture: skin-cluster bbox pinned at the boundary,
> occluded westward -- not the status bar). Record dumps over two
> full replays give a clean active/inactive discriminator: synth
> candidacy now requires $340+obj != 0. Inactive slots (the static
> eyeball spawns 19-25, uninitialised garbage) read $340==00 on
> every one of 1,802 learns (with $4E0==FF and all other record
> bytes zero); every active or moving object (0,1,3,13,14,15,16,
> 17,18) reads 02/06 on every learn. The centre restriction is
> removed: the girl crosses off256 continuously (skin count
> constant in replay), eyeball template hits are 0 in centre AND
> margins (previously filled the west margin on a pan, live capture
> 3790). (b) Dialog left-edge dashes (live capture 3065): band repaint at
> rel1 painted decode over solid dialog blue on rows where the
> pattern verdict and age test had not yet engaged. bank_ui now
> also exempts a solid-fill row (background one flat colour where
> the decode row is not; attribute lag keeps the backdrop colour
> in-row so never qualifies). Rel1 dialog diff 0 across the
> replay's dialog window; frame logs identical.
>
> **CORRECTION 11 (live capture: latch scoring axes; synth gate relaxed).**
> (a) The doubling+seam-bar one-frame artefacts recur live-only
> (f2900, f2927: identical signature, +68 magenta px,
> ghost offset (+2,-3) canvas px; absent headless). The SDL loop is
> sequential (run, frame_end, show), so it is the latch pick: the
> CORRECTION 9 scoring used whole-pair candidates {rule, prev,
> latch} -- the true alignment can be (prev_x, latch_y), which no
> pair represents -- and step-8 sampling aliases on 8px-periodic
> textures. Scoring now covers all four axis combinations at step
> 3, only when candidates differ, and logs scores under
> CRYS_WS_SYN_TRACE (LATCHSCORE) for the next live occurrence.
> (b) An overworld slime popped into the east margin only at
> activation (f3871, mid-margin; margin and gate healthy
> before). The CORRECTION 10 $340==0 gate is relaxed to the
> full-empty record ($340==0 AND $4E0==FF AND $3A0/$460/$480/$4A0
> all zero -- the measured inactive-slot signature): a populated
> pre-activation record now synth-shows in the margin, true
> inactive slots stay excluded (eyeball template hits still 0
> centre and margins in replay). CAND trace lines (pre-gate,
> under CRYS_WS_SYN_TRACE) record every uncaptured candidate's
> record bytes for the next diagnosis. Frame logs identical.
>
> **CORRECTION 12 (live capture: sprite Y bias; per-object spawn latency).**
> (a) Painted sprites sat 1px above machine-drawn ones: anchors are
> OAM Y coordinates (caller stores desired_y-1; PPU draws at
> OAM_Y+1), and both capture and synth inherit the -1 -- invisible
> while mask-covered in native cols, but a 1px step at the seam on
> margin->native handoff (live-capture replay: girl skin ytop 86 in
> margin vs 87 machine, stepping exactly at off8). Paint Y is now
> anchor+1; replay ytop constant 87 across the seam. The earlier
> anchor-vs-anchor offline checks could not see this (both sides
> biased equally). (b) Ghost hair/doubled part for exactly the
> animation-switch frame (f2900, f2927, f3000:
> identical +68px, offset (+2,-3)): the per-part spawn-latency path
> painted a new-animation part (new key) at the new emission's
> anchor while the machine still showed the previous emission.
> Spawn latency is now per OBJECT (new parts paint immediately
> only if the object has no previous-snapshot parts at all);
> animation-change parts wait one frame and paint machine-aligned
> via the snapshot. Latch scoring at those frames had already
> picked correctly (5070/5120 at f601) -- not a latch fault.
> (c) Behind-BG dapple shadows (live capture 2833-2840): a green NPC
> walking behind a roof at the west seam, head front / body behind
> per-part priorities -- machine-faithful in native cols; margin
> replication uses decode bg_v. Single-tile/column one-frame BG
> flips (3510 roof tile, 4424 grass tile, 4598 seam line) do not
> reproduce headless and score correctly in LATCHSCORE; they
> remain live-only transients under diagnosis (SPR_DUMP next run).
> Frame logs identical; dialog 124px (109 baseline + Y-shift
> surface).
>
> **CORRECTION 13 (live capture: fringe suppression + paint provenance).**
> One-frame all-sprite doubling recurred (f3357/f3494) with
> latch pick exonerated again (LATCHSCORE 5072/5077 at both frames)
> and paint list exonerated (snap1-only, counts normal; anchors
> uniform per stamp in DUMP). Fringe pixels carry sprite palette
> colours, offset by exactly one emission delta -- a painted copy
> from the wrong emission time base, mechanism not yet identified
> (candidates: present composed against a neighbouring learn's
> state on catch-up frames). Defensive fix: sprite paint in native
> cols is suppressed within 2px of any machine sprite pixel (mask
> dilation), which removes any <=2px fringe copy regardless of
> source; margins/stripe unaffected, culled edge parts (off>=256)
> unaffected. PAINTLIST now logs snapshot stamp maxima + shown,
> and PAINT lines cover obj1, so the next occurrence carries full
> provenance. Girl seam Y verified constant in replay; ghost scan
> (on-magenta > off+20) empty; frame logs identical.
> Live38 follow-up: no doubling at all; one residual 1px seam
> strip on animated sand (f4361) with shown/snaps/stamps all
> verified correct in trace (PAINTLIST stamp maxima line up;
> no LATCHSCORE candidates that frame). Attributed to CHR
> animation-bank phase: the build-time cache holds one phase of
> the sand-sparkle pattern; when the live phase differs, the
> bank exemption copies native pixels in the rel1 band while the
> margin keeps cache phase -- a 1px pattern discontinuity at
> off8 for the flip frame. Cosmetic and rare; a per-tile
> frame-pattern refresh would risk the scroll-phase wrong-bank
> errors the cache exists to avoid, so it is accepted for now.
>
> **CORRECTION 4 (live capture wolves): the full Δ.** The borrow was
> only half of it: Δ = 16·($05 hi byte) + 16·borrow — the caller
> subtracts scroll as a 256-based 16-bit value (`SBC $04` / `SBC
> $05`, plus `SBC #$0F` on borrow, at `$8157`–`$8160` in bank
> `$0E`) while scroll ticks are 240-based, so each screen-row of
> vertical scroll adds 16px of anchor offset. Town objects
> (hi=0) showed only the borrow term; overworld wolves (hi=3–4)
> sit 48–64px from the naive placement, jumping at synth↔captured
> handoffs in both directions. Verified over 13,291 captured
> parts: exact for every non-player object (player off by 3 at
> deep-south scroll, pre-emission frames only). Wolves continuous
> through both former jump frames after the fix; frame log
> byte-identical; sprite-off A/B clean in cols 8–255.

Verification (recorded vector + slot, headless present-out vs stock
screenshots, `--ram-init zeros`): stationary camera, no input — **0
centre pixels differ over 300 frames** (was 72,986 before the three
protections). Diagonal crossing f2600–2699 — centre diffs confined to
rel cols 0/1/30 (10,148 / 1,041 / 1,496 px over 100 frames, the
gate-flagged lag columns); predictor-vs-presented mismatches only the
ty37 sprite row. Frame log mod-on vs mod-off byte-identical
(40,918,596 bytes over 2,700 frames). Windowed replay (Xvfb,
`win_test15`) shows the door fully formed at the crossing frame
f2636; an earlier red-cluster-width "dip" metric was an artifact —
door tile `$15` is mostly v=1 (colour `$20`), so its red part is
inherently ~3px wide in stock and presented alike.

**Tooling note (same capture series): `play_record.sh` mod selection.**
Captures were inheriting whatever the last windowed session left in
`build-cycle/mods/state.toml` (shared mutable state the window reads and
rewrites). Ported from the sibling project's `SDB_MODS`: `CRYS_MODS` is a
feature-id list (`crop-overscan`, `widescreen`; unset or empty = stock —
no mod is on unless named), generated into `state.toml` in both the
capture's private catalog and `build-cycle/mods/` before every run, with
`[feature.values] aspect` (from `CRYS_ASPECT`) directly beneath the
widescreen feature when enabled. Stock 4:3 is simply
`tools/play_record.sh <name>` with no `CRYS_MODS` at all.


