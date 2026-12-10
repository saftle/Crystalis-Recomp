# Verification & Testing

How to check a change in this repository. The user-facing summary is in
[`README.md` → Verification](../README.md#verification); this file is the
full gate manual. (Structure follows the sister project's gate manual.)

Ground rules:

- **State bytes decide; pixels eyeball.** Cross-renderer RGB never matches
  exactly (palette emulation differs). CIRAM/RAM/OAM byte comparison
  against MesenCE is the gate; pictures are confirmation by eye.
- **A gate that cannot run is not a pass.** Most instruments print a count
  or a per-frame table; silence or zero examined frames is a broken
  instrument, not a clean result. Check it ran before believing it.
- **Find the first divergent frame.** Classify the layer (codegen, runner,
  config, game logic) before fixing anything.
- **`--ram-init zeros` on every comparison run.** The default is `pattern`;
  every tracked vector was recorded with `zeros`, and the game reads
  uninitialised RAM for branch decisions (research §11).
- **Headless runs are stock unless you pass `--mods-root`** — that is the
  intended A/B. The window always reads the catalog beside the executable.
- **One `nes_game` per mod catalog** (`build-cycle/mods/state.toml` is
  shared mutable state).
- **Windowed and headless runs can be different machines** (see
  [`known-issues.md`](known-issues.md)). Analyse a capture where it was made.

## Iterative testing procedure

After any `src/game.toml`, `src/cycle_seeds.txt`, or `CMakeLists.txt` change:

1. **Rebuild**: `cmake --build build-cycle -j$(nproc)`. CMake re-runs
   codegen when `game.toml` changes, but does **not** watch
   `cycle_seeds.txt` on its own — a seeds-only edit needs an explicit
   reconfigure first (full flags in `build_and_run.sh`). A build that
   finishes in under a second after a seeds change has not regenerated
   anything; check the generated dir under
   `build-cycle/cycle-nes_game/<rev>/`.
2. **Cheap invariant**: the run's summary must show ~29,780 cycles/frame
   (`341 × 262 / 3 = 29780.5`). A run not near 29,780 is not timing right.
3. **Config actually loaded**: the coverage line must show resolved entries
   and no "could not load game config". A malformed TOML fails silently
   and the build still succeeds (see known-issues).
4. **Co-simulation gate** after anything that can change codegen (below).
5. **Seed changes**: seeded vs unseeded frame logs must be byte-identical
   (`cmp` the `--frame-log` over 60 frames and over a playthrough). If they
   ever differ, the seeds are wrong.

Known baselines (measured 2026-10-16, research §2–§3): stock unseeded boots
to the title menu by frame 2500 at 29,779.7 cycles/frame, 5.9% native;
seeded is identical at 100% native (10,307 roots, 21 banks), 4.9% faster
over 10,000 frames.

## Co-simulation against MesenCE (the accuracy gate)

```bash
venv/bin/python3 tools/tas/input_to_tas.py tas/vectors/crys_boot.input \
  --out tas/crys_boot.tas.json --frames 60
venv/bin/python3 tools/tas/run_tas.py --tas tas/crys_boot.tas.json \
  --frames 60 --out tas/runs/boot60s --shot-stride 1
venv/bin/python3 tools/tas/diff_tas.py tas/runs/boot60s
```

60-frame boot result at the correct alignment: CIRAM and OAM byte-exact,
RAM differing only at `$01FA`, palette only at the four masked sprite
entry-0 mirrors (`$3F10/$3F14/$3F18/$3F1C`). Re-run after seed changes;
the figures must not move.

Two alignment traps, both measured every run by `diff_tas.py`:

- **The sides label frames one apart.** Cycle N holds what Mesen frame
  N−1 held. A constant ±1/±2 offset on counters is an indexing
  difference, not a bug. `diff_tas.py` prints the score for each
  candidate shift (`k+1`, `k+0`, …); `--frame-shift N` pins it.
- **Picture and state need different shifts.** They snapshot at different
  points in the frame. Deriving one shift from RAM and reusing it for
  pictures compares them a frame off. `diff_tas.py` detects both.

Never map either side to palette indices to compare pictures (0.0% match
on identical frames). Compare per-channel RGB at tolerance **64/255**;
the picture layer is informational, not a gate — trust CIRAM and look at
both sides.

What a real divergence looks like (research §6, §6.1a, §10): over a full
played session the picture still agrees (median 15 px over 1,085 gameplay
frames on the 14,434-frame route) while byte state diverges progressively
from ~frame 215 — every class a counter sampled a fraction of a cycle
apart (`$06FF` F0/00, `$0008` 00/FF). A large byte diff alone is not a bug
report: check which addresses, whether it accumulates, and whether the
picture moved. This game is frame-timing sensitive (delaying every input
edge by one frame, MesenCE against itself, is visible from frame 320), so
byte-exact state over thousands of frames is not attainable by two
independent implementations. The claim supported is "renders correctly",
not "state is byte-exact".

Known-benign residuals (masked in `diff_tas.py`; a new one is not benign
until understood): sprite palette entry-0 mirrors above; `$01FA`
oscillating `0x98 ↔ 0x9A`; boot frames 0–2 CIRAM (power-on init modelling,
byte-exact from frame 3).

**Ask before running the full TAS harness or blargg.** They take many
minutes and blargg gates the shared engine, not this game. (`tools/blargg/`
is not ported in this project; see `docs/plan.md` item 3.)

## Verifying the overscan crop

Presentation only, by construction (`present` hook, no guest writes):

1. `--frame-log` with crop on vs off: **byte-identical**.
2. `--screenshot` stays 256×240 with the crop on (co-simulation path);
   `--present-out` shows 248×222.
3. The presented picture is the exact sub-rectangle
   `raw[4:226, 8:256]`; against MesenCE cropped identically
   (`8:4:0:14`): 0 of 55,056 pixels differ at tolerance 4 (research §4.4).
4. `venv/bin/python3 tools/overscan_crop.py margin <frames>` re-derives
   left/right/bottom from the status-bar box.

## Verifying widescreen

Full gates in [`widescreen.md`](widescreen.md) §23.8; the standing checks:

1. **Frame log byte-identical**, feature on vs off **and** with the
   margin-sprite hooks firing (hooks return 0, read-only).
2. **Centre pixel-exact**: presented native block vs stock crop
   (55,056/55,056 px at checked frames, research §23.8).
3. **Gate verdict**: settled frames 846/846 ok on the town walk; typical
   8/768 bad cells, worst ~10%. A gate-declined frame presents no margin
   (solid black outside native cols) at unchanged canvas width.
4. **1×1 locations**: margins pure black — the clip is the fallback.
5. Measure with `--present-out --present-every 1` only. At any other
   stride the compositor is skipped and counts are meaningless.

## Verifying the picture filters (CRT + upscaler)

Presentation only, last stage of the present chain, over whatever the
crop or widescreen presented.

1. **Guest untouched**: `--frame-log` byte-identical to the unmodded
   baseline with each of CRT-only, scaler-only (each algorithm) and both
   on — measured over the 2,895-frame playthrough (both on) and boot60
   (each algorithm). `--screenshot` never sees them; `--present-out` does.
2. **Sizes are the filter's arithmetic, on this cart's pictures**:
   stock CRT 768×720, crop CRT 744×666, stock EPX 768×720, stock MMPX
   512×480, stock xBR3@4× 1024×960, crop EPX+CRT 744×666 (scaler's
   factor only — the mask composes at 1:1), wide 21:9 xBR2 1554×666.
   Measure with `--present-out --present-every 1`; a stride above 1
   skips presenting and measures nothing.
3. **Catalog path**: a `state.toml` enabling `crt`/`upscaler` (with
   `[feature.values]` directly beneath the feature it belongs to) arms
   the same stages without CLI flags; an unknown `--upscaler` value
   refuses with exit 2.
4. **Window scale**: with either filter on, the window's own scale must
   be 1 — the filter sizes the window, and its scale multiplies again.
   The stage prints this when a feature arms; it cannot read the scale.

## Verifying PPU overclocking

This one deliberately changes console timing, so the gates are about
stock inertness, the applied count, and no spurious input — not about
frame-log identity while it is on (that would contradict the feature).

1. **Off is stock**: `--ppu-overclock 0` (and the feature disabled in a
   catalog) leaves the playthrough `--frame-log` byte-identical to the
   unmodded baseline. This is also patch 003's inertness proof: at stock
   timing `apu_controller_cycle()` is never called.
2. **The count lands**: at 262 lines the run's cycle total doubles
   (~59,560/frame over `crys_playthrough`); the activation message and
   the power-on `(applied)` line both print. A catalog-enabled run
   (`scanlines` in `[feature.values]`) doubles the same way.
3. **No spurious input**: on the playthrough vector the title still
   leaves on the scripted START at f2400 — presented frames at f2250
   (pre-START) and f2500 differ from stock by 17 and 13 pixels over 64,
   i.e. the same title and the same post-START scene, not a press that
   fired inside the added window. Invalid values (999, non-numeric)
   refuse with exit 2.
4. **Honest scope**: the measured gain here is segment-dependent
   (intro ~40 frames ahead by f1250 at 262; gameplay mostly identical
   at the same frame). Do not quote the sister game's work-tick gain
   for this cart.

## Verifying the cheats

Unlike the presentation mods, a cheat changes the guest on purpose — so
every gate here is about the engine being correct, not about how it
looks. (`src/crys_cheats.c`; the shipped file's provenance is in
`cheats/README.md` and `NOTICE.md`.)

1. **Off is byte-identical to stock.** With the default `.cht` loaded
   (199 codes from its 132 entries, every row off) the boot60
   `--frame-log` is byte-identical to the unmodded baseline, and the
   exit report reads 0 freeze writes / 0 substitutions armed.
2. **Codes land, read back from state — not from the log line.** A freeze
   (`--cheat 03C1:FF`) shows `$FF` at `$03C1` in the frame log's RAM at
   frame 59; a conditional (`03C1?00:FF`) lands while its compare holds
   and (`03C1?42:FF` against zeroed RAM) leaves the stock byte alone.
   Both directions, every time.
3. **Game Genie ≡ raw.** `--cheat GOSSIP` (the technical notes' worked
   example: `$D1DD` ← `$14`) and `--cheat D1DD:14` produce byte-identical
   `--hash-out` over the same run. Never check the decoder with a copy
   of itself in Python.
4. **Undecodable codes are reported, not ignored** (`03C1:FG` prints
   `cannot decode …` on stderr).
5. **Arm/disarm over TCP.** The menu is a mouse widget no script can
   drive, so the `cheats` TCP command (`op list|on|off|offall`) is the
   gate: list shows the armed row, `off` reports `restored:1` and puts
   the saved byte back, `offall` restores again. Two traps, both
   measured: the command is **`cheats`**, not `cheat` — the engine's own
   QA poke command took `cheat` first and dispatch returns the first
   match, so a duplicate registration is silently never served; and TCP
   needs a `NESRECOMP_DEBUG_TCP=ON` build (build-cycle is configured
   that way; a build without it refuses `--tcp` with exit 2).

6. **The menu still has its host rows.** With 199 cheat rows the menu's
   host array (built-ins → game rows → Mods rows → Quit/Save
   states/Rewind, into one fixed array) overflowed at 128 and silently
   dropped Save states — patch 004 raises it to 512. Gate:
   a windowed menu screenshot shows the System section and its Save
   states row with the full cheat file loaded.
7. **Rows toggle individually.** Toggling one menu row changes only
   that row (windowed screenshot gate). The row key's prefix length is
   derived from the literal (`sizeof("crys.cheat.") - 1`), never a hand
   count — the sister project's `sdb.` prefix is one char shorter, and
   a stale constant makes every row parse as index 0, so all rows
   mirror each other.

## Verifying the demo system

Separate unit from the presentation mods (`src/crys_demo.c` +
`src/crys_demo_ui.cpp`): it records and replays guest state, not pixels.

1. **Recording captures the RNG anchor.** `--demo-record NAME` saves a
   state at recording start (with background capture enabled first, so
   the state carries the record the loader's validate hook expects)
   and the input schedule via the `--record-input` machinery.
2. **Replay reproduces the run.** A recorded `crys_playthrough`
   (2,895 frames from power-on) replays from its archive with a
   byte-identical `--hash-out` to the direct `--input` run. That
   equality is also the proof that replay feeds **both** input paths
   (`cyc_session_logical_input()` and `cyc_set_controller()` for the
   `$4016` hardware registers) — either one alone loses the run.
   Loading tries the state with background capture off, then on,
   so archives saved either way load.
3. **Full cycle over TCP** (`demo` command, needs the
   `NESRECOMP_DEBUG_TCP=ON` build): `start → stop → load → pause →
   resume → stop_playback` walks idle → recording → idle → playing →
   paused → playing → idle, and `list` shows the archives. While
   paused, `demo_frame_begin` feeds no new steps and re-publishes the
   held buttons, so host input cannot steer the paused machine.
4. **Browser opens.** `demo browse` (or the menu's Browse Replays row)
   opens the ImGui overlay listing `replays/*.crysdemo` beside the
   settings path with frame counts from each archive's meta; loading
   from it closes the browser. Screenshot gate: the overlay lists the
   recording with its anchor frame.
5. **Traps, both measured:** filename-suffix offsets come from the
   literal (`".crysdemo"` is 9 chars where the sister project's was 8;
   a hand-counted 8 made listings find nothing), and `--demo-list`
   alone opens the launcher and waits — pass a headless flag
   (`--frames 1`) for the listing-and-exit path.
6. **Not a replacement for `tools/play_record.sh`** (plan item 10):
   no screenshots, no trace, no two-state anchor+probe check.

## Verifying remove sprite limit

Presentation only: the redraw reads live OAM and the background
capture at present time; it writes no guest state and needs no hooks.

1. **Guest untouched**: `--frame-log` over `crys_playthrough`
   byte-identical to the unmodded baseline with the feature on
   (the step-0 hash). This is stronger than the sister project's
   flicker mod, whose culling half changes guest timing by design.
2. **Effect is exactly the hardware drops**: presented frames
   (`--present-out --present-every 1`) differ from stock on **98 of
   2,895** frames — 82 inside the measured >8-per-scanline windows
   (frame-log f1903–1910 and f2028–2113; top diff 394 px, restored
   sprites visible whole), and 16 frames outside them at ≤9 px
   (priority-edge pixels). Every other frame is pixel-identical.
3. **Wide mode composes, and does not break redraw-edges.** On a wide
   canvas the stamp blits only OAM sprite pixels onto the compositor's
   canvas (native columns 0..7 skipped, background never stamped):
   measured over the playthrough at 21:9, ws+flicker presented output
   is **identical** to ws-only on every frame — the widescreen margin
   paint already restores those sprites in native columns, and the
   decode-painted edge bands survive underneath by construction. (The
   first implementation restamped the whole native block from the
   background capture and overwrote the redraw-edges paint with
   streamer-late tiles; measured, then replaced by the blit-only
   wide path.) Frame logs: ws-only ≡ ws+flicker ≡ step-0 baseline.
4. **Honest limit**: DrawMetasprite's cursor wrapping past slot 63
   (29 frames pinned at 63 visible slots) loses parts guest-side
   before OAM; those are not recovered and not claimed. A
   previous-frame-captures presentation was measured and discarded:
   this game rebuilds OAM every frame, so it ghosts sprites the game
   has since hidden (a constant 207 px figure on the town-entry
   frames where the live-OAM redraw diffs 0).

## Verifying the diorama

Experimental v0 profile (`src/crys_diorama.c`): flat floor, scene
samples rows 0–191, bottom status band restored after the render,
page-clear visibility only.

1. **Guest untouched**: `--frame-log` over `crys_playthrough`
   byte-identical to the unmodded baseline with the feature on.
2. **Status band intact**: presented rows 192–239 are pixel-identical
   to stock on every one of the 2,895 frames (the band is snapshotted
   from the input and restored full-width after the scene); the
   playfield above it differs (that is the scene).
3. **Stand-down frames are the stock picture**: frames with no
   visible OAM (boot logo, transitions) diff 0 against stock.
4. **Wide interplay**: on the 21:9 canvas the scene samples the
   native block and paints full-width; the bottom band restore
   covers the status bar's margins too. Measure with
   `--present-out --present-every 1` only.
5. **Known v0 limits, measured not hidden**: title/story screens are
   not excluded (no clean discriminator exists on this cart —
   `$6C==1` is a real overworld location, interiors sit at scroll 0;
   both were tried by measurement and rejected); culled objects have
   no card (no presented-list source on this game); the floor is
   flat. Play it before trusting any of it.

## Verifying the audio default (band-limited synthesis)

Presentation of the audio stream only; the guest must not move.

1. **Guest untouched**: `--hash-out` over `crys_playthrough` byte-identical
   between the default (band-limited) and `CRYS_AUDIO_SYNTH=legacy`;
   `--frame-log` byte-identical to the step-0 baseline (plan item 10).
2. **The modes actually differ**: `--wav-out` sample counts differ by
   exactly 31 (the synthesizer's fixed lookahead) over the same run, at
   lag-0 correlation ~0.999. Identical WAVs mean the power-on request
   never landed — check that first.
3. **The saved choice wins** (patch 002's whole point): a windowed run
   (`xvfb-run`, `--exit-after`) with a keyless config persists
   `Synthesis = band-limited`; a config carrying `Synthesis = legacy`
   stays legacy. Measure the persisted key, not the sound.

## Engine-change procedure (submodule bumps)

Game checks cannot isolate engine regressions, so engine changes get both
gates: (1) the co-simulation gate above; (2) the engine's own suite —
**ask first**, it is upstream's gate and takes many minutes. The active
patch posture (submodule dirty with exactly `001-frame-state-capture` and
`002-game-default-audio-synthesis`, `003-controller-clock-during-extra-scanlines` and `004-menu-item-capacity`, 139 insertions and 1 deletion in 9 files) is recorded in
[`patches/active-patches.md`](../patches/active-patches.md); verify
`git -C external/nesrecomp diff --stat` matches it line for line before
and after any bump.

## 6502 disassembly (analysis, not verification)

```bash
venv/bin/python3 tools/dis65.py "roms/Crystalis (USA, Europe).nes" <hex addr> <count> <file offset>
```

Dependency-free on purpose (no working capstone/py65 in the venv). File
offset by slot — the `$8000` formula is valid for `$8000-$BFFF` only:

```
$8000-$BFFF:  offset = 16 + (bank4k * 0x1000) + (addr - 0x8000)
$C000 slot:   offset = 16 + (bank4k * 0x1000) + (addr - 0xC000)
fixed bank:   offset = 16 + 0x3E000 + (addr - 0xE000)
```

Nothing errors on a wrong offset; it decodes into plausible-looking
instructions. Confirm with a byte-compare against the ROM before coding
from a disassembly (research §4.12).

## Frame comparison pipeline (informational only)

```bash
./tools/frame_gen/run_frames.sh "roms/Crystalis (USA, Europe).nes" 100 nes_reference
./build_and_run.sh --frames 100 --shot-every 1 --screenshot cyc_shots/shot.png
python3 tools/compare_frames.py --ref nes_reference --recomp cyc_shots --frames 100
```

Rename first (backend `shot_00000.png` vs Mesen `frame_0000.png`) — the
comparison silently reads zero frames without it and reports a clean pass.
Note the `--screenshot` literal-path trap (known-issues).
