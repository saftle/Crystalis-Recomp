# Crystalis NES Recompilation — Project Plan

> **Where this is.** The cycle-accurate backend builds and runs the stock ROM
> with zero game-specific work: it boots, plays its intro and reaches the
> `CRYSTALIS` title screen with a `START / CONTINUE` menu by frame 2500
> (research §2). Native coverage is **100%** at boot and in gameplay, from
> 10,307 seed roots across 21 banks (research §3). A 60-frame boot **and** two
> full played sessions (2,895 and 14,434 frames) have been co-simulated against
> MesenCE and **pass** (research §5, §6, §10); item 0's remaining work is a third
> route. Widescreen **is** possible on this cartridge and **ships**: the map is
> wider than the nametable and the game streams it through as the camera walks,
> so the margins show the map the game has drawn — as the machine's own pixels,
> at a counted map position (research §19, §20). **Mechanism superseded by
> research §23**: the shipped feature decodes the whole location from ROM at
> the absolute camera (`$3C–$3F` + latch) instead of copying counted pixels;
> §19/§20 remain the measurements that settled the question.

## Where Things Stand

- **Backend**: cycle-accurate (`./build_and_run.sh` → `build-cycle/nes_game`,
  upstream `runner/cyc`). Stock ROM on accurate timing. `HOST_EXTRAS` carries the
  playthrough recorder and a diagnostic; **two mods ship** and **one engine patch
  is active**.
- **Timing**: ~29780 cycles/frame against an NTSC model value of 29780.5.
- **Board**: mapper 4 (MMC3), 256 KB PRG / 128 KB CHR, horizontal mirroring,
  8 KB battery-backed work RAM. All header-derived; `game.toml` carries a title,
  the seed-file wiring and the margin-sprite hook sites (research §1).
- **Mods**: **two ship** — the overscan crop and the widescreen feature, both
  off by default and mutually exclusive. The widescreen feature presents
  16:9 / 21:9 / 32:9 with the map in the side margins; the margins carry the
  machine's own pixels, copied out of the frame as the camera passes over them,
  and the map's position is counted rather than read (item 6, research §19, §20;
  mechanism superseded by the §23 ROM decode — see the header note above).
  `tools/play_record.sh` captures a played session as a
  replayable vector **and pins the machine with a save state**, so a replay can be
  *checked* rather than hoped to match; `CRYS_TRACE=1/2/3` reports the game's
  scroll range, per frame, and per scanline (research §4.7, §16).
- **Verification**: **co-simulation against MesenCE, and it passes** — a 60-frame
  boot and two full played sessions, compared on every frame (research §5, §6,
  §10). The state divergence that remains is understood and invisible (§6.1a,
  §6.2a).
- **Upstream**: the engine submodule tracks pristine `origin/master` at its
  pinned revision (`2b4fcdb`) and carries **one active patch**,
  `001-frame-state-capture`, applied by `setup.sh`. The patch is strictly
  additive and upstreamable as-is; `patches/active-patches.md` is the record.

## Open Items

0. **Co-simulation against MesenCE — the gate everything else waits behind.**
   **Steps 1–3 are DONE and passing** (research §5). What remains is step 4.

   Done: `tools/tas/` + `tools/frame_gen/` + `tools/compare_frames.py` ported and
   adapted; a 60-frame boot compared with `--ram-init zeros` on both sides. The
   result is **CIRAM and OAM byte-exact, and all of 2 KB of RAM agreeing except
   one fast counter** (`$01FA`, which oscillates `98↔9A` and reads ±2 on sub-frame
   sampling phase). Palette differs only at the four documented sprite entry-0
   mirrors. Then a **recorded playthrough** (§6) — `tools/play_record.sh`, 2,895
   frames, title → naming → story → dungeon → overworld → town — compared on
   every frame.

   **The RNG question is answered: it did not materialise.** The session crosses a
   dungeon and the picture stays identical; the addresses that diverge from frame
   ~1980 are player and timer state, not an RNG cell. CIRAM is within 16 bytes on
   **97.7%** of frames and the two sides are visually indistinguishable.

   Along the way the harness found two traps worth keeping (§5.1, §6.4): **the two
   sides label frames one apart**, and **the picture and the state snapshot at
   different points in the frame, so they need different shifts**. Both are now
   measured and printed every run.

   **Both routes are now co-simulated.** The second, 14,434 frames long, covers a
   shop purchase, equipping, a save, a death and a restart (research §10). Over
   1,085 gameplay frames the picture differs by a **median of 15 pixels** of
   61,440; the shop and equipment screens are identical. CIRAM is byte-exact on
   77.8% of compared frames. The state divergence is understood: it starts at
   frame ~215 (§6.1a) and the chaos test (§6.2a) shows the game is so
   timing-sensitive that *some* divergence is unavoidable between any two
   implementations.

   **Sprite-evaluation order is settled.** It was the one divergence class that
   could have mattered. Restricted to the scanlines where more than eight sprites
   overlap, and split by whether the two sides held the same OAM that frame: on
   the 4 frames with identical OAM the overflowing scanlines are **pixel-identical
   — zero pixels** (research §8.5). The engine advances `oam_addr` by 4 in OAM
   index order and stops at eight, which is what hardware does. Where overflowing
   lines *do* differ, the OAM contents differ too, so it is the state divergence
   of §6.1a rather than the evaluator.

   **`$01FA` is masked** in `diff_tas.py` with the evidence recorded alongside it,
   so the 60-frame boot now reports **zero** RAM byte-differences at the correct
   alignment instead of 14. Its neighbours and the other understood counters are
   deliberately left unmasked so a real divergence cannot hide behind a label.

   *Remaining:*
   1. **A third route** — a boss, the ending — if the first two are ever doubted.
   2. **Power-on RAM in the TAS format.** `tas/*.tas.json` carries no RAM state and
      `run_tas.py` hardcodes `--ram-init zeros`, so a **third-party** TAS replays
      only if it was recorded under one of the three modes `--ram-init` accepts
      (research §11). Our own vectors are unaffected — both were recorded with
      `zeros`. **Measured and now better-founded than when this was written:**
      the three published 100% TASes all need FCEUX's `0000FFFF` power-on fill,
      which *neither* side of the harness can express, and all three target a
      different ROM dump — research §12. So closing this needs an arbitrary-WRAM
      path on the cycle side *and* a MesenCE change, and only buys third-party
      compatibility. **Not recommended** unless a published TAS is a goal.
   3. **Seed coverage vs. a full route.** A full TAS's Mesen CDL touches **16 of
      16 PRG banks and 90.8% of the payload** (research §12.5). Comparing that
      against `src/cycle_seeds.txt` is blocked on mapping the cycle backend's
      4 KB bank ids to the ROM file's 16 KB PRG banks — the documented trap in
      AGENTS.md. Cheapest closure is an engine-side dump of
      `(bank, addr) -> file offset`.

1. ~~**Raise native coverage**~~ — **DONE: 5.9% → 100%, at boot AND in
   gameplay.** **10,307 seed roots across 21 banks**, merged from **three**
   `--miss-log` runs (an idle boot and two recorded playthroughs);
   `src/cycle_seeds.txt` wired by `[game] cycle_seed_file`. 0 interpreted ROM
   cycles at boot, 3 and 6 on the two playthroughs. Research §3.

   The first attempt seeded from a 5,000-frame **boot** only and reached 49.4% in
   gameplay. Each playthrough's miss log then shared **exactly one address** with
   the file. Boot-only seeds made this cart hookable on its title screen and not
   in a dungeon, and one playthrough alone would still have left the shop,
   equipment and save code unseeded.

   Two honest notes on what it bought:

   - **It is barely a speed fix.** 86.2 s → 82.0 s over 10,000 frames — 4.9%,
     reproducible. The LLE PPU is the bottleneck; the interpreter never was. Do
     not reach for seeds as a performance knob.
   - **It changed nothing else, and that is proven.** Sequenced after item 0
     precisely so this could be checked: the seeded and unseeded builds produce
     **byte-identical frame logs**, all 8,129,532 bytes over 60 frames, and 392 MB
     over the 2,895-frame playthrough. The seeds moved execution from the
     interpreter into recompiled code and altered the emulated result not at all.
   - **Two playthroughs, not one.** A third of the file came from a *second*
     recorded session (shop, equipment, save, death, reload), which overlapped
     the first by one address and opened three banks nothing had touched.

   The reason it was worth doing is item 6's prerequisite: a hook site only
   exists in recompiled code, so at 5.9% **no mod could be written against this
   cart at all** (§3.1).

2. ~~**Battery-backed save RAM**~~ — **DONE. Diagnosed completely, and it is the
   game's own design** (research §7).

   The cart has 8 KB of NVRAM at `$6000-$7FFF`. Crystalis writes a real save, the
   emulator loads it, and blocks 0 and 1 survive a cold boot byte-for-byte. The
   engine is exonerated: `prg_ram = 0` and `prg_nvram = 8192`, so power-on clears
   zero bytes, and `save_load` → `cyc_power_on` ordering is what makes it safe.
   **No engine patch is needed for any of it.**

   **Block 2 is the player's position** — map id `$6C` at `$7DF0` and two
   nibble-swapped coordinate words at `$7DF1`-`$7DF4`. CONTINUE restores it
   verbatim via `$BD60`. And `$F1CD` → `$F219` overwrites exactly those bytes with
   a ROM template on every cold boot, under a guard that lives in **work RAM**
   (`$0182-$0184` = `'USO'`), so it is gone after every power cycle. The
   template's `$7DF0` is `$00` — byte-identical to NEW GAME's `STA $6C` with
   `A = $00`.

   **The integrity check cannot notice**: `$F219` writes the template to both the
   live and shadow copies, and the template's own tail is `41 4D 49`, so
   "live == shadow and tail is `'AMI'`" passes on a blank block. Block 2 is also
   the only block with no checksum and no repair path — its two COPY3 entries are
   `$7D00 → $7D00`, self-copies that do nothing — and its live copy at `$6D00` is
   never read by gameplay code at all.

   **This would happen on real hardware.** Not worth fixing: a mod that preserved
   block 2 would be deliberately unfaithful. Recorded so the symptom is never
   misdiagnosed as an emulator bug again.

3. **blargg CPU suite on this engine** — the engine gate, for the day the
   submodule is bumped. **Ask before running it**: it takes many minutes and it
   says nothing about Crystalis, only about the shared engine. Nothing here has
   needed a patch yet, so this is insurance rather than a current gate.

4. ~~**MMC3 scanline IRQ**~~ — **DONE: the game uses it (research §9).** 12 writes
   to `$C000` and 12 to `$C001`, all in the fixed bank, and the handler at `$F443`
   performs a **mid-frame scroll split**: `$2006` and `$2005` are written mid-frame,
   then the latch is reloaded with bit 7 kept so the IRQ stays enabled.

   It fires in this build — `CYC_MMC3_TRACE=1` records **1,215 assertions over
   2,060 frames, on scanlines 136–189 at dot 261**. The engine models it properly
   (latch/counter/reload/ack, clocked off PPU A12, MMC3B/C semantics), and the
   co-simulation validates the timing: a split on the wrong scanline would be
   plainly visible, and the pictures match MesenCE across 2,895 frames.

   **No action.** The split is the HUD-over-playfield effect the old note
   suspected, and it is now confirmed rather than assumed.

5. ~~**Sprite behaviour**~~ — **MEASURED (research §8).** The sibling project
   spent its first phase on sprite flicker; this cart is a different game and
   nothing was known about it either way.

   **Crystalis does exceed the NES's 8-sprites-per-scanline limit** — on **91 of
   2,884 gameplay frames (3.16%)**, peaking at **19 sprites** on one scanline,
   concentrated in the overworld just after the dungeon (frames 2028–2113,
   overflow on scanlines 107–113). It will therefore drop sprites **on real
   hardware**; that is the hardware rule, not a defect.

   `hw_ppu.c` models the limit rather than approximating it: eight secondary-OAM
   slots, eight output units, the `$2002` overflow bit, and **the hardware
   sprite-overflow bug** where the byte index steps with the object index.

   And overflow is **not** a source of divergence here. At frame 2080, dead
   centre of the largest overflow run, the two sides differ by 811 pixels — but
   scattered across 140 scanlines with only 3% inside the overflow band, where a
   dropped sprite would be a contiguous 8×8 block. That is the general state
   divergence of research §6.1a, not overflow handling.

   *No fix is warranted and none ships.*

6. **Widescreen — POSSIBLE, and BUILT. §18 said it was not; §19 undid that; §20
   built it.**
   *Re-measured 2026-10-19 by a played walk through the whole town (research §18),
   and corrected the same day by a second walk through the town's streaming
   (research §19). The margins are built and measured in research §20.*
   The earlier closure rested on a correlation; this one rests on the game's own
   screen builder and its own writes:

   - the builder is a rectangle drawer at `$81F0` with a **hard-coded stride of
     32** and a self-describing `[ptr, W, H]` source block;
   - the town's header is `D2 99 20 20` at PRG `0x259D0` — W and H both `$20`, a
     self-pointer to its own width byte — and its 1024 bytes of tiles at
     `0x259D4` are followed immediately by **the next block's header**;
   - over 970 frames the game wrote **0** runs of ≥32 bytes into page 1
     (`$2400`–`$27BF`); page 1 holds one distinct tile index across all 960 bytes;
   - page 0 is repainted **column by column while the camera stands still**
     (frames 2866–2969: scroll X pinned at 113, columns 5→16 written) — i.e. a
     periodic repaint, not a camera-driven stream.

   **The margin is the machine's own pixels, and its position is COUNTED** — see
   research §20 for the model and the numbers. The two rules that matter:

   - **Count the map position, never read it.** The scroll's nine bits name a
     cylinder; reading it put the town's house on the far side of the canvas,
     mirrored, where the border wall should have been. The user's own capture of
     frame 2601 had **128 of 135** east columns carrying a mirrored duplicate of
     the house; the build as it now stands has **0 of 135**.
   - **The crop cuts a hole in the MIDDLE of the canvas** — it removes the
     native's own eight left fill columns — so the **west** margin has to supply
     them back, or the map has an eight-column hole at the seam.

   The gate passes on **3,898 of 3,900** frames of the town capture — the two it
   declines are the boot fade, where the world is stale and declining is right,
   and frame 3237 — and the margin's art is contiguous with the picture at
   16:9, 21:9 and 32:9, its extent following the camera as it walks (research
   §20.5).

   **A vertical camera move was read as a new screen, and the map was thrown
   away** — the margin vanished on every vertical move and had to be rebuilt by
   walking horizontally. Found from a windowed capture, and fixed in research
   §20.8. **It took two reports to get right**, and the second report is the
   more useful half:

   * the clear test now compares the picture shifted **vertically** as well as
     horizontally, and requires that the camera did not move at all;
   * and the **real** cause of what the first fix exposed — a **seam**, with the
     margin's art at the wrong height — is that the engine's vertical accessor
     is `page * 240 + coarse * 8 + fine` and **the page bit belongs to the
     status bar's address**, so it jumps by a multiple of 240 while the camera
     moved two pixels. The movement is now the raw delta **modulo 240** (the
     PPU's coarse-Y wrap), the count is wrapped into that cylinder, and the
     strip's rows are indexed modulo it.

   Over a 5,451-frame capture the clears fall from **27 to 16** (the 11 that go
   are the vertical pans), the gate's declines from **691 frames to 111**, and
   the frames where the margin holds the map from **2,419 to 3,106**. The
   margin's art then matches the machine's own picture at the predicted map
   column **and row** on every frame sampled.

   **The crop and the widescreen feature both ship**, off by default, and they
   share an exclusive group: the wide feature presents the crop itself, because
   the crop's 8/4/0/14 pixels would otherwise sit at the outer edge of a wide
   frame. The first wide canvas — the game's own 248×222 box centred with
   backdrop either side — was **deleted**: it needed `001-frame-state-capture`,
   and it could not have shown this game's map, because the map is wider than the
   box. The engine question that would have to be answered *first* on a future
   cart that does have off-screen world is §4.11, the per-line fetch record.

   ### How wrong this item has been

   Five times, in three directions, and the last correction is the only one that
   measured the map instead of inferring it. Worth reading in order, because the
   failure repeats — and note that the *third* and *fourth* wrong answers were
   both found by a walk through the town that was itself sound.

   **Wrong 1 — the wrong measurement.** "The horizontal world is 256 columns",
   measured on a **2,500-frame boot**, which never reaches a map that pans.

   **Wrong 2 — the wrong direction, for far longer.** A camera range of
   **`[-7, 492)`** was read as **499 columns of world**, "about twice the
   nametable", "the game streams columns through a 256-wide window as the camera
   moves", and written into this file, `AGENTS.md` and `README.md`. **It was a fact
   about the camera, not the map.** Three measurements close it:

   | | measurement | reading |
   |---|---|---|
   | does the nametable slide? | camera 220 → 180 is 5 tiles of pan; **913 of 1,024** tiles byte-identical, changed columns scattered (6, 14, 22–27, 30) not shifted | a window that slides rewrites columns. This one does not move |
   | is the picture a shifted copy of itself? | aligns at **exactly +40 px**, the camera delta, at **5.95%** against **27%** at ±1 | the map is whatever the nametable holds |
   | can the cart address a second page? | `ciram_index()` drops v **bit 10** on reads *and* writes; `HW_MIRROR_HORIZONTAL` takes A10 from bit 11 | **256 columns is a hardware ceiling on every screen** |

   `venv/bin/python3 tools/world_extent.py <a.png> <b.png>` runs the second one, and
   searches **signed** shifts — the one-sided version of that search is what read as
   "no peak, so the world is wider" and cost the retraction.

   **Wrong 3 — a third direction, from the builder.** This file then claimed the
   game's screen builder was `$C67D`, "a descriptor-driven VRAM blitter: 32
   four-byte entries at `$6200`", and used it as the proof that the nametable is a
   screen rather than a window. **It has 8 entries, not 32**, and it never draws the
   map at all — over a 14,434-frame playthrough it fired on six frames' worth of
   water and torch animation (research §4.10's supersession note, §18.2). The
   conclusion happened to survive; the evidence cited for it was wrong.

   **Wrong 4 and 5 — the played walk itself** (research §18.7): a 264×237 shift-chain
   that drifted on the town's vertically periodic stone wall, and the "237 rows ≈ the
   32×60 tilemap" inference built on it, plus "your walk showed more of the town"
   and a 256-wrap test whose search range made the conclusion unreachable by
   construction.

   **The rule that catches all five: a number the game hands you is a statement
   about the window, never about the map.** A nametable's capacity is not a map's
   width; a camera's travel is not either. And **a clamp is the exception that
   proves it** — see the next section.

   ### The clamp, and why it is the one that works

   The sibling bounds its whole margin on `[cam_min, cam_max + viewport) = [40, 480)`,
   read out of **its own code** and verified byte-exact: `LDA #$28 / CMP $61 / STA $61`
   at `$E6AF` and `LDA #$E0 / CMP $61 / STA $61` at `$E6B9`, so the camera is held in
   `[40, 224]`. Its source calls that "a statement about the *game*", and it is —
   a clamp is an **inequality the level designer authored**, so it states a limit.
   The min and max of a walk are only where the player happened to stop, which is
   wrong 2 above. **The distinction is clamp vs travel, and it is the whole reason
   the sibling's margins are real pixels in the right place.** Crystalis has no such
   clamp to read, and needs none: §18 settled the question directly.

   ### What carries forward, none of it wasted

   **So the engine's two documented routes both terminate here**, as its
   `docs/CUSTOM_RENDERER.md` §4 says they would: classic re-expand needs "the game's
   own nametables already containing more world than the 256-px viewport", and the
   custom renderer is for when "the game does not have the off-screen content in the
   nametables". A wide canvas here can only be a wider frame around the same 256
   columns.

   The overscan **crop** ships and is independent. The compositor, the seam gate and
   the measured 248×222 geometry are the reference for any future cart — see item
   6b, the only one of this still open.

   **The world cache is gone, and its removal is retraction 4 of this item.** It was
   a 160-column world tile cache anchored on the camera (`camx >> 3`), built to stand
   in for "the part of the map the 32-column window is not holding" — the premise the
   table above disproves. Because the camera **wraps** (145 → 236 → 505), that anchor
   took ~64 values for 32 physical columns: the same column was cached at two world
   positions, and the margins showed real map tiles at the wrong offset. Correct
   assets, wrong location, a different area after the next pan. **A margin that shows
   real pixels from the wrong place is worse than a margin that shows nothing**, and
   it is invisible to any gate that checks colour rather than position.

   **Closed also:** "which other areas pan" no longer matters. The town pans, the
   cave does not (its camera is 0 for all 501 frames from 2,000 to 2,500), and no
   screen can exceed 256 columns anyway.

   ### The map ahead, and an implementation to model

   **Research §22** reads the closest thing to this feature that exists — the
   `RCRness` widescreen PR, by the engine's own author — as a model. It is a
   **world cache indexed by absolute world x**, decoded from the ROM, rendered in
   world space, with the native picture copied over the centre and the decode
   gated against the machine pixel for pixel.

   **The engine half transfers completely.** That PR's 949-line engine patch is
   explicitly a *backport* of the SMB renderer API into their older fork, and
   **this project's pinned submodule already has every call**, with matching
   signatures and the same width table (stock 256 / 16:9 426 / 21:9 560 / 32:9
   854 / fit). The feature already uses them. **Zero engine work.**

   **The data half does not, and both of its enablers are now measured absent
   here:**

   - **No decodable world.** RCR's cache comes from a clean ROM-side room
     directory. Crystalis's map's tile data is **not** in the ROM as plain
     nametable data: the town's streamed columns, its rows, the whole 32×30
     nametable, and the column at the drawer's stride of 32 all return **0
     matches** against the 256 KB PRG. The map reaches the nametable through the
     `$6000` window, refilled from a computed ROM pointer, and the chunk sequence
     is compiled into code (§18.8: no table of block pointers).
   - **No absolute camera.** RCR reads it from two RAM bytes. Here **no** RAM
     byte, word or dword equals the camera's world x — or that plus any constant
     in ±1024 — on more than 90% of the town's walk. **The map's position has to
     be counted, and would have to be counted in a world-cache design too.**

   **So the architecture is better and the source is the reason.** A world cache
   would fix the staleness, the ~50% fill and the aliasing — but only if it is
   filled from something that knows the map, and the machine's own picture does
   not know the map ahead.

   **Three ways forward, and the choice is the owner's:**

   **THE THREE WAYS FORWARD HAVE CHANGED, and route B is now MEASURED and
   WORKS** (research §22.12). The expansion routine is `$EB91`; it is called
   through the engine's isolated scope; it reproduces the machine's own window
   exactly; and **the frame log with the calls in it is byte-identical to a
   baseline run with none — the guest never saw them**. A sweep that pokes one
   zero-page variable at a time found the selectors: **`$31`** (the screen),
   **`$34`** (the camera's X), **`$36`** (the camera's Y), **`$66`** (the
   source pointer), **`$67`** (the attributes) — and **`$31` produced a map row
   the game had not drawn yet**, which is the map ahead.

   | | what it buys | what it costs |
   |---|---|---|
   | **A. Decode the map from the ROM** (the PR's way) — **IMPLEMENTED (research §23.8)** | the whole location decoded host-side: map ahead and behind, full height, fresh animation, absolute camera, no guest calls beyond a bank switch | **§22.7's "closed" verdict searched the wrong layer** (expanded PPU tiles, which are computed). One layer down the data is plain bytes: metatile screen blocks + tileset corner/attribute tables (§23.2). Measured exact offline (100% tile/attribute agreement on picture-visible rows) and in the shipped build (gate 846/846, centre pixel-exact, frame log byte-identical). The five §22.7 searches were real but searched for the expansion's *output* in ROM. |
   | ~~**B. Ask the game's own decoder**~~ — **SUPERSEDED by route A (§23)**; its "$31 = area" and "$6080 attributes" claims were wrong ($31 is the signed dy delta; attributes stage at `$6100`) | the map ahead, exactly: the game's own art, so it cannot be wrong about it; and **one call covers a whole row of 32 tiles**, so one call per map row fills the margin's width | **everything is measured (research §22.13–§22.14).** The position mapping is done (`$31` = the area, `$36` = the row, and the camera's X does not enter it at all); the calls are free (4,096 of them cost 0.4 s); the row's **32 tile indices are at `$6000`** and its **8 attribute bytes at `$6080`**, both read inside the scope; the CHR bank the expansion selects is in effect inside the scope; and `crys_recon_tilerow()` renders the list — **2048 of 2048 pixels** equal the machine's own nametable row. **The proof: with the camera's `$31` and its high bit set, 240 of the 256 swept rows are rows and attribute sets the game drew 584 frames later, at a camera position it had not yet reached.** **⇒ WHAT IS LEFT IS THE WIRING: the compositor has to call the expansion per map row, render the row, and place the tiles at the margin's columns — and the gate has to compare the result against the machine where the two overlap.** |
   | **C. Narrow the claim** | nothing new; the feature ships as it stands | the claim becomes "the map behind you", and the staleness and the ~50% fill are documented rather than fixed |

   **Under every option**, two things from that PR are worth taking: **never
   repeat neighbouring data to fill a margin** (a margin shows the world or it
   shows nothing), and **label the feature experimental** — in the option usage,
   the startup message and the docs, which is what that PR does.

   **AND TWO THINGS THIS PROJECT SHOULD TAKE FROM IT THAT ARE NOT ABOUT THE
   WORLD AT ALL:** the gate's stronger form — compare the **source** against
   the machine over the whole playfield, not the margin against a prediction —
   and the fact that the **camera is in RAM** (`$34`/`$36`, §22.10), which
   removes the aliasing class outright: the scroll's nine bits name a cylinder,
   and the game's camera does not.

   **⇒ THE FEATURE IS SPECIFIED AND PROVEN; ONLY THE WIRING INTO THE
   COMPOSITOR IS LEFT.** The wiring is row by row (research §22.15): set the
   camera variables, call `$EB91` in an isolated scope, read the 32 tile
   indices from `$6000` and the 8 attribute bytes from `$6080`, render the row
   inside the scope, place the tiles at the margin's columns. **`$36` is the
   map's Y exactly (181 of 181 frames) and `$34` is the map's X.** **The one
   fact still open is the COLUMN PLACEMENT, and the gate settles it rather than
   an argument** — the expansion at the camera's own variables already equals
   the machine's own nametable row 2048 of 2048 pixels, which pins it. **And
   the fallback is not optional: a screen with no second screen has no ahead,
   and the feature must fall back to the strip rather than show nothing —
   that is measurable and it is the next thing to establish.** And the wiring is bounded: one call per map row the
   margin shows (about 28), 0.076 ms a call, the tiles and the attributes both
   read inside the scope, and the renderer already written.

   **AND ONE MEASUREMENT THAT SHRINKS THE PROBLEM:** the map is 30 rows and the
   nametable is 30 rows, so **the whole map's height is always in the
   nametable** — the camera does not scroll the map vertically at all. The
   margin's band is the nametable's rows, and the expansion can be asked for
   each of them. **⇒ The "the margin cannot show the map's full height"
   objection (§20.6.4) does not apply to the vertical: it was about the
   picture's band, and the expansion is not bound by the picture's band.**

6b. **`cyc_render_line_scroll_y()` reports the wrong row on a scrolling frame.**
     *Open, and the cause is NOT established. The measurement that named it is
     sound; what is missing is the mechanism, so there is nothing to patch yet.*

   **This is an engine question, not a Crystalis question, and it outlives the
   widescreen feature.** The composite renderer is gone, but the accessor is still
   wrong, and the sibling project reads the same two accessors to reproduce its own
   background. Worth raising with them regardless of anything here.

   **What was measured, while `001-frame-state-capture` was still applied.** It is
   active now, so this was taken in a state the tree no longer holds. With it
   applied and the world cache removed, the seam gate over 2,701 frames of
   `tas/vectors/crys_town_right.input` declined 2,117 frames with a **mean seam diff
   of 9,181 px** over the judged map rows. On a frame where the map has been stable
   the same path reconstructs the playfield at **0.3% wrong** (frame 2550). So the
   reconstruction is right some frames and badly wrong on most.

   **Ruled out, with the instrument that ruled it out:**
   - the map being a frame stale — that was real, it was the engine patch, and it
     is fixed;
   - the attribute layout — textbook, settled against the boot control at 0.00%;
   - CHR banking moving mid-frame — 8 bytes at a fixed address, dot 6 of every
     visible line: lines 0-231 identical;
   - the palette being stale — 0 of 8 capture colours present in palette RAM marks
     a **fade**, and `tools/nes_palette.py` is how that is told from a bug.

   **Not ruled out, and the leading candidate.** `cyc_render_line_scroll_y()`
   reports the status-bar band at world y 179-187 and then 2 — inside the
   playfield's own rows rather than the HUD's, which is plainly wrong. Instrumented
   and decoded correctly (research §4.11.1 records the first pass's decode error,
   and the corrected decode superseded it), the discrepancy is **+3 coarse rows on
   144 of the 192 playfield lines**, -27 on 24, +15 on 18, +14 on 6 — **24 world
   pixels**, and it is not a uniform lag or a fixed scanline offset. That is why
   every shift scan (k = -3...+3) missed it: the error varies by line, so no single
   offset fits.

   **What would close it.** One instrumented build recording, per line, the address
   the PPU actually presented at the nametable fetch commit, diffed against
   `cyc_render_line_scroll_*`. If it holds, the fix is narrow: `capture_line()`
   (`hw_ppu.c:47-55`, called at dot 1 from line 1113) must record a `v` from which
   the accessor returns the row the line actually fetched. **Ask before touching the
   submodule, and never commit in it.** A patch goes in `patches/`, strictly
   additive — a new field on `CycLine` and a new accessor, leaving
   `cyc_render_line_scroll_*` untouched so every other recomp stays byte-identical.

   **The lesson that outranks the item:** a cross-check written in a second language
   is a second implementation, and it carries its own bugs. It produced a
   confident, wrong, load-bearing answer here twice. Score with the instrument that
   ships, and cross-check by *looking at the pictures* — the two side-by-side PNGs
   settled in an afternoon what three scripts did not.
7. ~~**Input reaching the guest**~~ — **DONE.** Two recorded playthroughs, 84
   and 712 input steps, reaching the title menu, character creation, a dungeon, a
   shop, a save, a death and a reload. Research §6.

   The route is measured, so a hand-written vector has a chance: `START` pressed
   at frame **2400** leaves the title screen (it is on an attract timer, and input
   outside roughly frames 2200–2490 is ignored rather than queued); the story
   intro runs from ~3100; the character-naming keyboard is up from ~5400 and
   **START skips it**.

   Worth recording because the path to that answer was bad twice: three
   hand-written vectors missed the window and were read as "the game ignores
   input", and a later sweep comparing colour counts at 400-frame intervals
   concluded input did nothing when it plainly worked. `--record-input` settles it
   in one run because it logs what the **guest** read, so a press consumed by a
   host overlay never enters the vector at all.

8. **How long does an anchored replay stay the same machine?** *Open, and new.
   The tooling exists and the gate goes green; what is unmeasured is the
   horizon.* Research §16, `tools/state/README.md`.

   `tools/play_record.sh` now writes a save state at `CRYS_ANCHOR` (default 2400)
   and `tools/state/state_check.py` asks whether a replay loaded from it came back
   to the same machine. **Measured: three captures, 0 differing guest bytes at 9
   frames past the anchor** (§16.2), with the APU chunk's 13–14 bytes the only
   difference.

   **Three captures at one gap is not a horizon, and every one of them anchored on
   the title screen.** The sibling project found the onset is *content-dependent* —
   a scripted capture drifted where a played session had not, at the same gap — so
   do not write a frame count down.

   *What would close it:* anchor inside the dungeon and the town rather than on
   the title screen, and sweep `CRYS_ANCHOR_PROBE` until the guest chunks diverge.
   Two captures differing in **content** is the experiment; two of the same capture
   at different gaps only re-measures the lag. Note the probe cannot reach the
   clean window reliably — writing a state costs the window 3–5 frames — so this is
   a curve, not a threshold.

   *Also open, and worth the same caution:* whether the windowed/headless
   divergence AGENTS.md records as open and unattributed is what a drifting
   `DRIFTED` would be made of. This item measures it; it does not explain it.

## Explicitly Not Started, and Why

Stated here so their absence reads as a decision rather than an omission.

- **Mods, generally.** **Two ship** — the overscan crop and the widescreen feature
  (item 6). The sibling project's compositor is worth reading before writing any
  display feature, but its game-specific findings are for a *different* cartridge
  and are not inherited.
- **`tools/blargg/`, `tools/widescreen/`, `tools/flicker/`.** Port when something
  needs them — `tools/widescreen/` in particular is the sibling's game-specific
  analysis for a *different* cartridge and would need rewriting, not copying, so
  the right move is to read its `src/sdb_host_extras.c` and re-derive. **Ported:**
  `tools/play_record.sh`, `tools/tas/`, `tools/frame_gen/` and `tools/dis65.py`.
- **Battery in `game.toml`.** It is not a `game.toml` key. The header drives it.

## Key References

| | |
|---|---|
| [`research.md`](research.md) | ROM specifications, the first run and its measurements, native coverage, what is possible on this cartridge, the tooling traps |
| [`AGENTS.md`](../AGENTS.md) | Operating manual: rules, invariants, traps, and the verification discipline |
| [`README.md`](../README.md) | Quick start and what is actually verified |
| [`patches/active-patches.md`](../patches/active-patches.md) | Engine patches — one active, and the record of it |
| NESRecomp `runner/cyc/PROJECTS.md` | The engine's integration contract: what a game project must supply |
| RetroPortingToolKit docs | House invariants, verification rituals, failure modes |