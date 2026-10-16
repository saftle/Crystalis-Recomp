# Crystalis NES Recompilation — Project Plan

> **Where this is.** The cycle-accurate backend builds and runs the stock ROM
> with zero game-specific work: it boots, plays its intro and reaches the
> `CRYSTALIS` title screen with a `START / CONTINUE` menu by frame 2500
> (research §2). Native coverage is **5.9%** (research §3). **No accuracy claim
> has been made yet** — nothing has been co-simulated against an oracle, which is
> item 1 and the gate everything else waits behind.

## Where Things Stand

- **Backend**: cycle-accurate (`./build_and_run.sh` → `build-cycle/nes_game`,
  upstream `runner/cyc`). Stock ROM on accurate timing. **No `HOST_EXTRAS`, no
  mods, no engine patches** — and that is deliberate rather than unfinished: see
  the standing note at the end of this document.
- **Timing**: ~29780 cycles/frame against an NTSC model value of 29780.5.
- **Board**: mapper 4 (MMC3), 256 KB PRG / 128 KB CHR, horizontal mirroring,
  8 KB battery-backed work RAM. All header-derived; `game.toml` carries a title
  and nothing else (research §1).
- **Verification**: none yet. This is the honest state and the next thing to fix.
- **Upstream**: the engine submodule is **pristine and unmodified** at its pinned
  revision (`2b4fcdb`). `patches/active-patches.md` is empty on purpose.

## Open Items

1. **Co-simulation against MesenCE — the gate everything else waits behind.**
   Nothing in this repository currently claims accuracy, and that claim is not
   free. The risk is documented in research §6 and should be checked first:
   Crystalis generates dungeons and loot from an RNG in RAM, so if the two sides
   do not agree on the RNG state before the first dungeon roll, the run diverges
   within seconds and every later frame is noise.
   *Do it in this order, because each step is much cheaper than the next:*
   1. Port `tools/tas/` from the sibling project (converters, `run_tas.py`,
      `diff_tas.py`, `mesen_tas.lua`) and `tools/frame_gen/run_frames.sh`. These
      are game-agnostic apart from a ROM path and a hash.
   2. Compare a **60-frame boot only** — before any RNG is touched — with
      `--ram-init zeros` on both sides. RAM / CIRAM / palette / OAM, byte-exact.
   3. Extend forward frame by frame and find the **first** divergent frame. Note
      its address and whether it is RNG state. That single fact decides whether
      the harness needs RNG pre-seeding before anything else is worth doing.
   4. Only then extend to the title screen and past it.

2. **Raise native coverage from 5.9%.** 1,811 ROM addresses run on the
   interpreter over 3000 frames (research §3). `--miss-log` has already produced
   the seed lines; `src/cycle_seeds.txt` and `[game] cycle_seed_file` are the
   mechanism. Two reasons to do it, in order of importance:
   - **It is a hard prerequisite for any mod.** A `[[mod_function_hook]]` site
     only exists in recompiled code, so a hook at an unreached address compiles,
     binds, reports a callback count, and never fires — looking perfectly healthy
     (research §3.1).
   - Speed, which is not a reason to care on its own.
   *After* item 1, so that a red diff is attributable to a single change. Seeded
   and unseeded runs must stay comparable, which means keeping a stock baseline
   frame-log around.

3. **Battery-backed save RAM.** The cart has 8 KB of NVRAM at `$6000-$7FFF` and
   the engine models it fully from the header (research §1). Untested: whether
   Crystalis actually writes save state, where, and whether a windowed save
   round-trips across a restart. Headless runs persist only with an explicit
   `--save-file`; a bare headless run silently saves nothing, which will read as
   "saves are broken" if not known.

4. **blargg CPU suite on this engine** — the engine gate, for the day the
   submodule is bumped. **Ask before running it**: it takes many minutes and it
   says nothing about Crystalis, only about the shared engine. Nothing here has
   needed a patch yet, so this is insurance rather than a current gate.

5. **MMC3 scanline IRQ.** Crystalis shows HUD and playfield together in places,
   which is the classic MMC3-`$C000` latch user. Whether the game drives the IRQ
   at all is unmeasured, and if it does, that is a timing path worth confirming
   against the oracle rather than assuming the picture is right.

6. **Sprite behaviour.** The sibling project spent its entire first phase on
   character flicker and found three separate mechanisms. **Nothing is known
   about Crystalis here and it must be measured, not assumed** — in either
   direction. An idle title screen says nothing about how 20 entities render in a
   dungeon. This is listed now only so it is not mistaken for an oversight.

7. **Input reaching the guest.** Trivial and currently untested: does the title
   menu accept a button press, and does pressing it advance past the menu. Cheapest
   possible item on this list and it closes the "is it actually playable or just
   rendering" question.

## Explicitly Not Started, and Why

Stated here so their absence reads as a decision rather than an omission.

- **`src/crys_host_extras.c` (HOST_EXTRAS).** None, and none until there is an
  oracle comparison. The sibling project wrote three mods against a build whose
  accuracy was already established, and every one of them needed re-derivation
  from the ROM rather than from the previous project. Writing a mod first would
  mean tuning it against a build nobody has checked.
- **Mod packages (`mods/packages/`).** Same reason. A manifest declares a
  feature whose implementation does not exist yet; that is a lie in a file.
- **`tools/blargg/`, `tools/widescreen/`, `tools/flicker/`.** Port when something
  needs them. The harnesses worth porting early are `tools/tas/` and
  `tools/frame_gen/` (item 1) and `tools/dis65.py` (needed the moment an address
  has to be confirmed).
- **Battery in `game.toml`.** It is not a `game.toml` key. The header drives it.

## Key References

| | |
|---|---|
| [`research.md`](research.md) | ROM specifications, the first run and its measurements, native coverage, the tooling traps |
| [`AGENTS.md`](../AGENTS.md) | Operating manual: rules, invariants, traps, and the verification discipline |
| [`README.md`](../README.md) | Quick start and what is actually verified |
| [`patches/active-patches.md`](../patches/active-patches.md) | Engine patches — empty, deliberately |
| NESRecomp `runner/cyc/PROJECTS.md` | The engine's integration contract: what a game project must supply |
| RetroPortingToolKit docs | House invariants, verification rituals, failure modes |