# Crystalis NES Recompilation — Project Plan

> **Where this is.** The cycle-accurate backend builds and runs the stock ROM
> with zero game-specific work: it boots, plays its intro and reaches the
> `CRYSTALIS` title screen with a `START / CONTINUE` menu by frame 2500
> (research §2). Native coverage is **100%** at boot and in gameplay, from
> 10,307 seed roots across 21 banks (research §3). A 60-frame boot **and** two
> full played sessions (2,895 and 14,434 frames) have been co-simulated against
> MesenCE and **pass** (research §5, §6, §10); item 0's remaining work is a third
> route. Widescreen is **possible on panning maps** and was wrongly ruled out
> until the town was measured (research §4.7).

## Where Things Stand

- **Backend**: cycle-accurate (`./build_and_run.sh` → `build-cycle/nes_game`,
  upstream `runner/cyc`). Stock ROM on accurate timing. `HOST_EXTRAS` carries the
  playthrough recorder and a diagnostic; no mods ship and there are no engine
  patches.
- **Timing**: ~29780 cycles/frame against an NTSC model value of 29780.5.
- **Board**: mapper 4 (MMC3), 256 KB PRG / 128 KB CHR, horizontal mirroring,
  8 KB battery-backed work RAM. All header-derived; `game.toml` carries a title
  and nothing else (research §1).
- **Mods**: two ship — the overscan crop, and a wide canvas that is honestly just a
  wider frame (item 6). `tools/play_record.sh` captures a played session as a
  replayable vector **and pins the machine with a save state**, so a replay can be
  *checked* rather than hoped to match; `CRYS_TRACE=1/2/3` reports the game's
  scroll range, per frame, and per scanline (research §4.7, §16).
- **Verification**: **co-simulation against MesenCE, and it passes** — a 60-frame
  boot and two full played sessions, compared on every frame (research §5, §6,
  §10). The state divergence that remains is understood and invisible (§6.1a,
  §6.2a).
- **Upstream**: the engine submodule is **pristine and unmodified** at its pinned
  revision (`2b4fcdb`). `patches/active-patches.md` is empty on purpose.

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
   `patches/` stays empty.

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

6. **Widescreen — NOT POSSIBLE on this cartridge. Closed, with the measurement.**
   *Research §4.7 and §4.9 are the record. This item has now been wrong twice, in
   opposite directions, and both errors were the same one: reading a number the game
   hands you as a statement about the map.*

   **First wrong:** it said the horizontal world is 256 columns, measured on a
   **2,500-frame boot**, which never reaches a map that pans.

   **Then wrong the other way**, for far longer: a camera range of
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

   **The game's own screen builder agrees.** `$C67D`, called from the NMI, is a
   descriptor-driven VRAM blitter: 32 four-byte entries at `$6200`, tile bytes copied
   verbatim from battery RAM at `$6000+Y` with `STA $2007`. **No map decoder, no
   per-frame expansion** — the nametable is a screen drawn once, and the camera pans
   across it (research §4.10).

   **So the engine's two documented routes both terminate here**, as its
   `docs/CUSTOM_RENDERER.md` §4 says they would: classic re-expand needs "the game's
   own nametables already containing more world than the 256-px viewport", and the
   custom renderer is for when "the game does not have the off-screen content in the
   nametables". A wide canvas here can only be a wider frame around the same 256
   columns, which is the pillarbox the engine already draws.

   **What carries forward, none of it wasted:** the overscan **crop** ships and is
   independent. The composite renderer, the seam gate and the measured 248×222
   geometry are the reference for any future cart — see item 6b, the only one of
   this still open.

   **The world cache is gone, and its removal is the third retraction of item 6.**
   It was a 160-column world tile cache anchored on the camera (`camx >> 3`),
   built to stand in for "the part of the map the 32-column window is not holding"
   — the premise the table above disproves. Because the camera **wraps** (145 → 236
   → 505), that anchor took ~64 values for 32 physical columns: the same column was
   cached at two world positions, and the margins showed real map tiles at the
   wrong offset. Correct assets, wrong location, a different area after the next
   pan. `crystalis.widescreen` now presents the game's own 248×222 box centred with
   backdrop either side, which is what a wide canvas honestly is when the map is
   one nametable wide.

   **Closed also:** "which other areas pan" no longer matters. The town pans, the
   cave does not (its camera is 0 for all 501 frames from 2,000 to 2,500), and no
   screen can exceed 256 columns anyway.

6b. **The seam gate still disagrees on most frames, and the cause is NOT
    established.** *Open. Everything below this line was measured with a
    cross-check harness written in Python that turned out to have a bug, so it is
    kept only as a record of what was ruled out, not as a diagnosis.*

   **What the host's own C code says.** After `patches/001-frame-state-capture.patch`
   fixed the frame-state staleness, and with the world cache removed, the seam gate
   over 2,701 frames of `tas/vectors/crys_town_right.input` declines 2,117 frames with
   a **mean seam diff of 9,181 px** over the judged map rows. On a frame where the
   map has been stable the same path reconstructs the playfield at **0.3% wrong**
   (frame 2550). So the reconstruction is right some frames and badly wrong on most,
   and nothing yet says why.

   **Ruled out, with the instrument that ruled it out:**
   - the map being a frame stale — that was real, it is the engine patch, and it is fixed;
   - the attribute layout — textbook, settled against the boot control at 0.00%;
   - CHR banking moving mid-frame — 8 bytes at a fixed address, dot 6 of every
     visible line: lines 0–231 identical;
   - the palette being stale — 0 of 8 capture colours present in palette RAM marks a
     **fade**, and `tools/nes_palette.py` is how that is told from a bug.

   **Not ruled out.** A **per-line vertical scroll record** disagreement is still the
   leading candidate: `cyc_render_line_scroll_y()` reports the status-bar band at
   world y 179–187 and then 2, i.e. inside the playfield's own rows rather than the
   HUD's, which is plainly wrong. The earlier "+3 coarse rows on 144 of 192
   playfield lines" figure came from decoding `ppu.vbus` at the wrong pipeline
   point and should not be cited again.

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

- **Mods, generally.** One ships — the overscan crop — and item 6 is the one open
  route. What is possible on this cartridge is measured in research §4; a wide
  canvas is possible on panning maps, and the sibling project's compositor is
  worth reading before writing any of it, but its game-specific findings are for a
  *different* cartridge and are not inherited.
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
| [`patches/active-patches.md`](../patches/active-patches.md) | Engine patches — empty, deliberately |
| NESRecomp `runner/cyc/PROJECTS.md` | The engine's integration contract: what a game project must supply |
| RetroPortingToolKit docs | House invariants, verification rituals, failure modes |