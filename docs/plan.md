# Crystalis NES Recompilation — Project Plan

> **Where this is.** The cycle-accurate backend builds and runs the stock ROM
> with zero game-specific work: it boots, plays its intro and reaches the
> `CRYSTALIS` title screen with a `START / CONTINUE` menu by frame 2500
> (research §2). Native coverage is **100%** (research §3). A 60-frame boot has
> been co-simulated against MesenCE and **passes** with CIRAM and OAM byte-exact
> (research §5) — item 0 is three-quarters done; what remains is extending the same
> harness past boot.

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
   mirrors.

   Along the way the harness found a trap worth keeping: **the two sides label
   frames one apart**, so comparing at the same index makes a correct build report
   a permanently red gate on a few counter bytes. `diff_tas.py` now measures and
   prints the shift every run (§5.1).

   *Remaining, in order:*
   1. **Extend forward past the intro, frame by frame, and find the first
      divergent frame.** This is the RNG question and it is still unanswered:
      Crystalis generates dungeons and loot from an RNG in RAM, so the moment a
      roll is compared decides whether the harness needs RNG pre-seeding. Note
      any divergent address and whether it is RNG state.
   2. Extend to the title screen, then into gameplay — which needs a recorded
      playthrough (`tools/play_record.sh`), since the title screen's attract
      timer defeats hand-written vectors.
   3. Mask `$01FA` only if it stays a sub-frame sampling artefact; if it drifts
      instead of oscillating, that is a real divergence and this gate is the
      thing that catches it.

1. ~~**Raise native coverage**~~ — **DONE: 5.9% → 100%.** 1,811 seed roots merged
   from a 5000-frame `--miss-log` run, across 8 of the cart's 64 four-KB banks;
   `src/cycle_seeds.txt` wired by `[game] cycle_seed_file`. 9 interpreted ROM
   cycles remain. Research §3.

   Two honest notes on what it bought:

   - **It is barely a speed fix.** 86.2 s → 82.0 s over 10,000 frames — 4.9%,
     reproducible. The LLE PPU is the bottleneck; the interpreter never was. Do
     not reach for seeds as a performance knob.
   - **It changed nothing else, and that is proven.** Sequenced after item 0
     precisely so this could be checked: the seeded and unseeded builds produce
     **byte-identical frame logs**, all 8,129,532 bytes over 60 frames. The seeds
     moved execution from the interpreter into recompiled code and altered the
     emulated result not at all.

   The reason it was worth doing is item 6's prerequisite: a hook site only
   exists in recompiled code, so at 5.9% **no mod could be written against this
   cart at all** (§3.1).

2. **Battery-backed save RAM.** The cart has 8 KB of NVRAM at `$6000-$7FFF` and
   the engine models it fully from the header (research §1). Untested: whether
   Crystalis actually writes save state, where, and whether a windowed save
   round-trips across a restart. Headless runs persist only with an explicit
   `--save-file`; a bare headless run silently saves nothing, which will read as
   "saves are broken" if not known.

3. **blargg CPU suite on this engine** — the engine gate, for the day the
   submodule is bumped. **Ask before running it**: it takes many minutes and it
   says nothing about Crystalis, only about the shared engine. Nothing here has
   needed a patch yet, so this is insurance rather than a current gate.

4. **MMC3 scanline IRQ.** Crystalis shows HUD and playfield together in places,
   which is the classic MMC3-`$C000` latch user. Whether the game drives the IRQ
   at all is unmeasured, and if it does, that is a timing path worth confirming
   against the oracle rather than assuming the picture is right.

5. **Sprite behaviour.** The sibling project spent its entire first phase on
   character flicker and found three separate mechanisms. **Nothing is known
   about Crystalis here and it must be measured, not assumed** — in either
   direction. An idle title screen says nothing about how 20 entities render in a
   dungeon. This is listed now only so it is not mistaken for an oversight.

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

7. **Input reaching the guest.** Trivial and currently untested: does the title
   menu accept a button press, and does pressing it advance past the menu. Cheapest
   possible item on this list and it closes the "is it actually playable or just
   rendering" question.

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