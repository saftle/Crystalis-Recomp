# Project Plan — Crystalis NES Recompilation

> **How to read this file.** Only what is open, in progress, or deferred,
> plus the current position. Completed items and decision records live in
> [`research.md`](research.md) and [`widescreen.md`](widescreen.md);
> gates live in [`verification.md`](verification.md); pitfalls in
> [`known-issues.md`](known-issues.md). Item numbers are stable IDs and
> are never reused. (Structure follows the sister project.)

## Where Things Stand

- **Backend**: cycle-accurate (`./build_and_run.sh` → `build-cycle/nes_game`),
  the only play path. Stock ROM boots to the `START / CONTINUE` menu by
  frame 2500 at ~29,780 cycles/frame, 100% native (10,307 seed roots).
- **Verification**: co-simulation vs MesenCE passes — 60-frame boot
  (CIRAM/OAM byte-exact) and two played sessions (2,895f and 14,434f,
  shop/save/death/restart). Picture median 15px over 1,085 gameplay
  frames; byte state diverges progressively, every class understood,
  none visible (research §5, §6, §10).
- **Mods**: two ship, both off by default, mutually exclusive — overscan
  crop (248×222) and widescreen (16:9/21:9/32:9, §23 location decode
  ahead included, margin sprites captured + synthesised).
- **Engine**: submodule pinned pristine `2cd4149`, two active additive
  patches (`001-frame-state-capture`, `002-game-default-audio-synthesis`;
  both upstreamable as-is).
- **Capture tooling**: `tools/play_record.sh` records a played session as
  a vector **and** pins the machine with save states
  (`tools/state/`); anchored replays match their window at +9 frames
  (research §16). Horizon unmeasured — item 8.

## Open Items

0. **Co-simulation — remaining routes.** Steps 1–3 are done and passing
   (research §5, §6, §10). What remains:
   1. **A third route** (boss, ending) if the first two are ever doubted.
      Also the natural way to grow `cycle_seeds.txt` toward those areas —
      seed from the deepest route, never a boot (each playthrough so far
      overlapped the seed file by exactly one address).
   2. **Seed coverage vs a full route.** A published TAS's Mesen CDL
      touches 16/16 PRG banks and 90.8% of the payload (research §12.5).
      Comparing it to `src/cycle_seeds.txt` needs the cycle backend's
      4 KB bank ids mapped to ROM file offsets — cheapest closure is an
      engine-side `(bank, addr) -> file offset` dump.
   3. Sprite-evaluation order is settled (§8.5: identical OAM →
   pixel-identical overflowing scanlines); `$01FA` is masked in
   `diff_tas.py` with evidence recorded there.

3. **blargg CPU suite on this engine** — engine gate for a submodule bump.
   **Ask before running**: many minutes, upstream's gate, says nothing
   about Crystalis. The harness itself (`tools/blargg/`) is not ported in
   this project; port it only when a bump is scheduled. Insurance, not a
   current gate.

6b. **`cyc_render_line_scroll_y()` reports the wrong row on scrolling
   frames (+3 coarse rows on 144/192 playfield lines, research §4.11.1).**
   Open, mechanism not established — nothing to patch yet. What would
   close it: one instrumented build recording, per line, the address the
   PPU actually presented at the nametable fetch commit, diffed against
   the accessor. The fix, when scoped, is narrow and additive (new field
   + new accessor in `hw_ppu.c` `capture_line()`, leaving the existing
   accessors untouched). **Ask before touching the submodule.** The
   shipped widescreen does not use this accessor for placement.

8. **How long does an anchored replay stay the same machine?** Tooling
   exists and the gate goes green; the horizon is unmeasured (research
   §16.2): 3 captures, 0 differing guest bytes at +9 frames, all anchored
   on the title screen. The sister project found onset content-dependent,
   so no frame count is written down anywhere. *What would close it:*
   anchor inside the dungeon and the town, sweep `CRYS_ANCHOR_PROBE`
   until guest chunks diverge. Two captures differing in **content** is
   the experiment; two of the same capture at different gaps only
   re-measures the lag.

10. **Port the sister project's mods.** In order: (1) band-limited audio as
    the passive default (SDB patch 007 renumbered `002`, declared in host
    extras; the synthesizer itself is already upstream at this pin);
    (2) CRT + upscaler picture filters; (3) PPU overclock, with SDB patch
    006 renumbered `003` (controller clock in the extra scanlines) landed
    first; (4) cheats; (5) the demo/replay system; (6) widescreen `fit` and
    `locked`-camera options on top of the shipped §23 decode; (7) a
    character-flicker mod, scoped by measuring whether Crystalis throttles
    its own sprites or only hits the hardware 8-per-scanline limit (research
    §8); (8) diorama, experimental. Skipped deliberately: `sdb_text`
    translation and patch 005 (single English cartridge), SDB's archived
    legacy patches. Step 0 baseline (2026-12-10, regenerable bins in
    `tmp/step0/`): frame-log SHA-256 — boot60 `a9ea91b4…` (8,129,532 B),
    playthrough `fb9ae178…` (392,249,352 B, 29,779.7 cy/f, repeat-identical),
    playthrough2 `771bd7f7…` (1,955,691,540 B, 29,780.0 cy/f), all 100%
    native; presented sizes 256×240 stock / 248×222 crop / 518×222 wide.
    Step 1 done: patch 002 applied, frame-log/hash-out identical to this
    baseline in both synthesis modes, WAVs differ by exactly the 31-sample
    lookahead, windowed seeding verified both ways (see
    `patches/active-patches.md`). Step 2 done: CRT + upscaler picture
    filters (`src/crys_display.c` and friends), frame-log identical in
    every on/off combination, presented sizes measured on stock/crop/
    wide pictures (see `docs/verification.md`). Step 3 done: PPU
    overclock with patch 003 (controller clock in the extra lines;
    MMC3 support itself needed no patch at this pin), stock log
    identical with the feature off, ~2× cycles/frame at 262 lines, no
    spurious title-leave; measured gain is segment-dependent (intro
    ~40f ahead), not the sister game's tick gain. Step 4 done: cheats
    (`src/crys_cheats.c`, libretro `.cht` with the libretro-database
    file shipped in `cheats/`), off = stock byte-identical, freeze/
    conditional/GG≡raw/TCP-disarm gates measured (see
    `docs/verification.md`). Found testing it: 199 cheat rows overflowed
    the menu's 128-row array and silently dropped Save states — patch
    004 raises it to 512, System section verified present. Step 5 done:
    demo/replay system (`.crysdemo` archives, menu/CLI/TCP), replay of a
    recorded playthrough byte-identical by `--hash-out`, TCP cycle and
    browser screenshot verified; suffix-offset trap recorded in
    `docs/verification.md`. Step 6 skipped by decision (2026-12-10).
    Step 7 done, scoped by measurement: guest cursor-wrap truncation
    exists (29 saturated frames) but the shipped feature fixes only
    the hardware 8-per-scanline drops (91 frames), by redrawing live
    OAM over the background capture — frame-log identical with it on,
    98 presented frames differ (82 in the overflow windows, ≤9 px on
    the other 16), and in widescreen mode it is blit-only onto the
    compositor's canvas (wide output identical to ws-only; the
    whole-block stamp that broke redraw-edges was measured and
    replaced). The captured-list model was measured and discarded
    (ghosts hidden sprites under this game's per-frame OAM rebuild).
    Step 8 done: diorama v0 (flat floor, bottom status band restored
    pixel-identical over the playthrough, frame-log identical;
    title/story exclusion measured and rejected — no clean
    discriminator on this cart, documented in `docs/verification.md`).

## Completed items

Decision rationale lives in `research.md` / `widescreen.md`, keyed to the
original item number. Brief status:

- **1** Native coverage 5.9% → 100% (10,307 roots, 21 banks, three
  `--miss-log` merges). Seeded/unseeded frame logs byte-identical.
  Rationale: research §3.
- **2** Battery-backed RAM — works, header-derived; block 2 (player
  position) is erased by the game itself on every cold boot, on hardware
  too. No patch needed, none wanted. Rationale: research §7.
- **4** MMC3 scanline IRQ — used for the mid-frame scroll split
  ($F443, 1,215 assertions/2,060f); engine models it, oracle validates
  the timing. No action. Rationale: research §9.
- **5** Sprite behaviour — measured: exceeds 8/line on 3.16% of gameplay
  frames (peak 19); engine models the limit + overflow bug; not a
  divergence source. Rationale: research §8.
- **6** Widescreen — shipped. The map is wider than the nametable; the
  feature decodes the location from ROM at the absolute camera
  (ahead included), clips to the location rectangle, gates decode vs
  machine NT, and captures/synthesises margin sprites. Frame log
  byte-identical on/off. Rationale: `widescreen.md` §23 (design
  history §§20–22). The "camera range = world width" and "no off-screen
  world" conclusions were both wrong; the settling measurements are
  research §19 and `widescreen.md` §23.2/§23.7.
- **7** Input reaching the guest — done, measured. START at f2400 leaves
  the title (attract timer ~2250–2505); naming screen skippable with
  START. Two recorded sessions, 84 + 712 steps. Rationale: research §6.

9. **Capture bindings port.** `play_record.sh` writes the window config
   from scratch (picture pins only); it does not copy the launcher's input
   map, so a launcher-configured keyboard player 2 is unbound in captures
   and vectors come out P1-only. The sister project fixed this by copying
   the `[Input]`/`[Keyboard.Player*]`/`[Gamepad.Player*]` sections from
   the launcher config (`SDB_BINDINGS=launcher` default, `=default` for
   stock reproduction). *What would close it:* port that copy
   (`CRYS_BINDINGS=launcher|default`), keeping the picture pins written
   from scratch, and verify with a two-player capture that `2:` lines
   appear. Until then the trap is documented in
   [`known-issues.md`](known-issues.md).

## Deferred

- **A release chain.** Implemented in `tools/release/` on the sister's
  design (one `release.sh`: Linux tarball, AppImage, Windows ZIP via mingw
  cross build + Wine gates, Flatpak; ROM never leaves this machine; no CI
  release workflow). Published as v1.0.0 (2026-12-10) — the first release,
  published with its notes saying plainly that it has not been fully
  playtested yet. Publishing is `tools/release/release.sh --publish`
  (tag + GitHub release) from a clean tree.

- **Third-party TAS replay (arbitrary power-on RAM).** The three
  published 100% TASes need FCEUX's `0000FFFF` fill, which neither side
  of the harness can express, and target a different ROM dump
  (research §11–§12). Closing this needs an arbitrary-WRAM path on the
  cycle side *and* a MesenCE change. **Not recommended** unless a
  published TAS is a goal; our own vectors (recorded `--ram-init zeros`)
  are unaffected.
- **Flag-alternative substitution coverage** (`widescreen.md` §23.7.3):
  Leaf exercises no `< $20` metatiles with set flag bits; no recorded
  vector reaches a sealed cave. Design snapshots `$62F0` and gates it;
  a played cave capture would close it.
- **`tools/blargg/`, `tools/widescreen/` (sister), `tools/flicker/`** —
  port on demand only, when something needs them. Ported already:
  `play_record.sh`, `tools/tas/`, `tools/frame_gen/`, `tools/dis65.py`,
  `tools/state/`.
- **Battery in `game.toml`** — not a key; the header drives it. Adding
  `[[sram_map]]` would be a mistake.
