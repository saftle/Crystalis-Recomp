# Crystalis NES Recompilation — Project Plan

> **Where this is.** The cycle-accurate backend builds and runs the stock ROM
> with zero game-specific work: it boots, plays its intro and reaches the
> `CRYSTALIS` title screen with a `START / CONTINUE` menu by frame 2500
> (research §2). Native coverage is **100%** at boot and in gameplay, from
> 7,642 seed roots across 18 banks (research §3). A 60-frame boot **and** a full
> 2,895-frame played session have been co-simulated against MesenCE and **pass**
> (research §5, §6); item 0's remaining work is a second route.

## Where Things Stand

- **Backend**: cycle-accurate (`./build_and_run.sh` → `build-cycle/nes_game`,
  upstream `runner/cyc`). Stock ROM on accurate timing. `HOST_EXTRAS` carries the
  playthrough recorder and a diagnostic; no mods ship and there are no engine
  patches.
- **Timing**: ~29780 cycles/frame against an NTSC model value of 29780.5.
- **Board**: mapper 4 (MMC3), 256 KB PRG / 128 KB CHR, horizontal mirroring,
  8 KB battery-backed work RAM. All header-derived; `game.toml` carries a title
  and nothing else (research §1).
- **Mods**: none. `tools/play_record.sh` captures a played session as a
  replayable vector; `CRYS_TRACE=1` reports the game's scroll range.
- **Verification**: none. Nothing about this game is verified against a reference
  emulator — that is the honest state and the next thing to fix.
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

6. **Widescreen, the Super Mario Bros way — only if it is wanted.**
   *What is and is not possible is measured in research §4; this item is the one
   route that could still work.* The nametable cannot supply a wider world here —
   the horizontal world is 256 columns and `$2400` aliases `$2000` — so the
   question is whether the game has more world than the nametable holds at all.

   The resident world is 256×480, so a map wider than one screen is almost
   certainly **not** fully in the nametable; the game writes tiles in as the camera
   moves. If so, a panning area has genuinely more world than the window shows —
   but **not in guest state**, because the tiles are not in the nametable yet.
   Getting them means finding the game's compressed map format in the ROM and
   reconstructing the world from it, which is what SMB's recomp does (*"re-runs
   the game's own area parser in isolation and caches the world, because SMB's
   world does not fit in its nametables"*).

   **First step is one hour of measurement, not code**: establish from a recorded
   playthrough whether a map is wider than 256 columns at all. Everything above
   follows from that, and it is cheap to check while item 0 is being done anyway.
   **Do not start the implementation before item 0** — it would be tuned against a
   build nobody has checked.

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

## Explicitly Not Started, and Why

Stated here so their absence reads as a decision rather than an omission.

- **Mods, generally.** None ship. What is possible on this cartridge is measured
  in research §4; item 6 is the one open route. The sibling project wrote its
  three mods against a build whose accuracy was already established, and each one
  needed re-derivation from the ROM rather than from the previous project — so a
  mod written before item 0 would be tuned against a build nobody has checked.
- **`tools/blargg/`, `tools/widescreen/`, `tools/flicker/`.** Port when something
  needs them — `tools/widescreen/` in particular is the sibling's game-specific
  analysis for a *different* cartridge and would need rewriting, not copying.
  `tools/play_record.sh` **is** ported; the harnesses worth porting next are
  `tools/tas/` and `tools/frame_gen/` (item 0) and `tools/dis65.py` (needed the
  moment an address has to be confirmed).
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