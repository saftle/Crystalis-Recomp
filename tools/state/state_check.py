#!/usr/bin/env python3
"""state_check.py - did the replay from the anchor reproduce the played run?

THE GATE
--------
A save state that pins the RNG is only worth something if a headless replay
loaded from it lands on the same machine as the windowed run it came from. The
anchor helper took two states out of the window -- one at the anchor frame and
one `--probe` frames later -- and you replayed from the first with
`--save-state probe_mem_frame`, producing the second's twin. So the question is
one comparison with nothing to interpret: are these two files the same machine?

WHY IT WALKS THE CHUNKS
-----------------------
Comparing the files as flat byte strings answers "are they the same" and not
"what is not the same", and a Crystalis state is 449508 bytes of which 132 are
audio. Saying "N of 449508 bytes differ" without saying *where* leaves the
reader to work out from a run of offsets that the difference was scattered
across RAM, CIRAM and the PPU. A save state is a tag/length chunk sequence
(`cyc_state.c`), so the same comparison can name the chunk every difference falls
in, which is the difference between "these two files differ" and "these two
MACHINES differ".

The chunk layout on this ROM, measured from a real state:

    CPU 20  HW 2072  TIME 8  CART 133720  PPU 4656  PICI 122880
    PICL 1440  PICB 61440  APU 132  TRAC 12  HOST 40  MOD 122952  END

and note the `MOD ` chunk's absence is itself worth 122952 bytes: see
"THE SIZE IS PART OF THE ANSWER" below.

RAM is deliberately NOT read out of the `HW  ` chunk: it sits at the offset of
the `ram` member of `HwMachine`, so pulling it out means depending on a C
struct's layout, and a tool that reported a RAM diff after the layout moved
would be reporting a lie about the machine.

THE SIZE IS PART OF THE ANSWER
------------------------------
Measured 2026-10-17 on this ROM: a state saved from the **window** is 449508
bytes and includes a 122952-byte `MOD ` chunk (`cyc.background`); the same run
replayed headlessly **without** `--mods-root` produces 326548 bytes and no such
chunk. The window reads `build-cycle/mods` unconditionally and cannot be pointed
elsewhere (`cyc_sdl.c`); the headless host reads nothing at all unless it is
given `--mods-root` (`cyc_session.c`: `if (!root) return true;`).

So `DIFFERENT SIZE` is not a formality -- it is the most likely first thing that
goes wrong here, it is a **configuration** difference rather than a machine
difference, and reading it as "the replay drifted" would be wrong in the
direction that matters. `play_record.sh` snapshots the catalog into `mods/` and
prints `--mods-root` on every replay command for this reason; if you run one by
hand, copy that flag across.

THE APU IS REPORTED AND NOT FATAL
---------------------------------
This is a scope decision, not a measurement, and it is worth being precise about
which part is which.

The *decision*: this gate asks "is the replay the same machine", and the machine
means CPU, RAM, PPU and the picture. The APU is the one chunk no measurement in
this project reads. The APU figure is printed on every run so it is never
invisible, and a change in it stays visible.

The *measurement behind it*. On this cart, at 9 frames past an anchor, the APU
differed by 13 bytes on one capture and 14 on the next two, while every guest and
mod chunk was identical in all three. In the sibling project, on the same engine
revision, the same chunk differed by roughly 15-24 bytes on every frame after the
anchor *including the first*, while every other chunk was identical there -- a
standing offset rather than a drift, and `--wav-out` on the replay did not remove
it. Three captures, so **no number here is a bound**, and the onset is
content-dependent in both projects. The APU chunk is the same 132 bytes on both
carts; the game behind it is not the same game.

WHAT IT IS NOT
--------------
Not a proof that the artifact reappeared, and not a bound on how long an anchor
holds -- nothing has been measured on that here yet. It reads no pixels. It proves
the replay is the same machine at one frame, which is the thing every measurement
taken at a replay depends on and the thing AGENTS.md warns is missing ("Do not
assume a headless replay of a windowed capture reproduces it").

Usage:

    # 1. replay from the anchor. play_record.sh prints this with the frames
    #    filled in; --save-state comes from anchor.json and is the WINDOW frame
    #    minus one (see the off-by-one in state_anchor.py), and --mods-root is
    #    NOT optional (see "THE SIZE IS PART OF THE ANSWER").
    ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --load-state tmp/<name>/state.bin --frames <total> \\
        --input tmp/<name>/repro.input --ram-init zeros \\
        --mods-root tmp/<name>/mods \\
        --save-state <probe_frame - 1>:tmp/<name>/replay.bin

    # 2. ask
    venv/bin/python3 tools/state/state_check.py tmp/<name>

Exit 0 the machine matches, 1 it does not, 2 examined nothing. 2 is the one to
read carefully: a missing anchor.json, an unwritten replay, or a `--save-state`
frame that never fired all produce it, and a tool that reports no difference
without looking is the failure this project keeps paying for.
"""
import argparse
import json
import os
import struct
import sys

HEADER = 32
#: Offset of Header.frame: char magic[8] then u32 version, prg_hash, cart_hash,
#: layout, program_crc (cyc_state.c). Named because a frame-index mistake is the
#: one difference here that is not about the machine.
FRAME_OFFSET = 28

#: The machine: CPU, RAM (inside HW), the cartridge, the PPU and the picture the
#: PPU produced this frame. A difference in any of these is a different machine.
GUEST = {"CPU", "HW", "CART", "PPU", "PICI", "PICL", "PICB"}
#: This project's own presentation mods' records, which a save state carries
#: (cyc_state.c writes MOD). Not the guest, but not the host either: a difference
#: here is ours. Absent from a state when no mod has records to write.
MODS = {"MOD"}


def frame_of(path):
    with open(path, "rb") as fh:
        head = fh.read(FRAME_OFFSET + 4)
    if len(head) < FRAME_OFFSET + 4:
        return None
    return int.from_bytes(head[FRAME_OFFSET:FRAME_OFFSET + 4], "little")


def chunks(blob):
    """[(tag, body_offset, length)] over a CYCSTATE file's tag/length chunks."""
    off = HEADER
    while off + 8 <= len(blob):
        tag = blob[off:off + 4].decode("latin1").strip()
        (ln,) = struct.unpack_from("<I", blob, off + 4)
        body = off + 8
        yield tag, body, ln
        off = body + ln
        if tag == "END":
            break


def diff_by_chunk(played, replay):
    """{tag: differing bytes} over the played state's chunks."""
    per = {}
    for tag, body, ln in chunks(played):
        per[tag] = sum(1 for i in range(body, min(body + ln, len(replay)))
                       if played[i] != replay[i])
    return per


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir", help="the capture directory (holds anchor.json)")
    ap.add_argument("--replay", default=None,
                    help="the replay's --save-state file (default <dir>/replay.bin)")
    args = ap.parse_args()

    ajson = os.path.join(args.dir, "anchor.json")
    if not os.path.exists(ajson):
        print(f"state_check: no {ajson}. The anchor never completed -- see "
              f"{args.dir}/anchor.log.", file=sys.stderr)
        return 2
    with open(ajson) as fh:
        rec = json.load(fh)

    if not rec.get("probed"):
        print(f"state_check: anchor frame {rec.get('anchor_frame')} was saved "
              f"but never probed, so there is nothing to compare against. "
              "state_anchor.py stops at exit 3 when the run ended first; "
              "re-capture with the probe frame inside the run.", file=sys.stderr)
        return 2

    played_path = os.path.join(args.dir, rec["probe"])
    replay_path = args.replay or os.path.join(args.dir, "replay.bin")

    if not os.path.exists(played_path):
        print(f"state_check: {played_path} is missing, though anchor.json claims "
              f"it. The capture directory has been mixed up.", file=sys.stderr)
        return 2
    if not os.path.exists(replay_path):
        print(f"state_check: no replay state at {replay_path}. The command to "
              "produce it, with the frames from anchor.json:", file=sys.stderr)
        print(f"    --load-state {os.path.join(args.dir, rec['state'])} \\\n"
              f"    --save-state {rec['probe_mem_frame']}:{replay_path}",
              file=sys.stderr)
        print("  (--save-state takes the WINDOW frame MINUS ONE: the window counts"
              " frames completed, the headless host saves after a frame ran.\n"
              "   state_anchor.py works that out once; this reads its answer.)",
              file=sys.stderr)
        return 2

    played = open(played_path, "rb").read()
    replay = open(replay_path, "rb").read()
    fa, fb = frame_of(played_path), frame_of(replay_path)
    # The ACHIEVED gap, which is not the one that was asked for: writing a state
    # costs the window frames, and the second save lands later than the first.
    gap = rec.get("probe_gap", rec["probe_frame"] - rec["anchor_frame"])

    if fa != fb:
        print(f"state_check: WRONG FRAME -- the played state is frame {fa}, the "
              f"replay's is {fb}. Nothing below is about the machine: compare two "
              f"different frames and the tool is the bug, not the replay.")
        print(f"             anchor.json says probe_mem_frame={rec['probe_mem_frame']}"
              f" for a window probe frame of {rec['probe_frame']}.")
        return 1

    if len(played) != len(replay):
        print(f"state_check: DIFFERENT SIZE -- played {len(played)} bytes, replay "
              f"{len(replay)}.")
        print("             A section is present on one side and not the other, so "
              "the two runs were not configured alike -- this is a CONFIGURATION "
              "difference, not a machine one.")
        print("             On this ROM it is almost always the mod catalog: the "
              "window reads")
        print("             build-cycle/mods whether or not you ask, the headless host "
              "reads NOTHING without")
        print("             --mods-root, and the windowed state carries a 122952-byte "
              "`MOD ` chunk the bare")
        print("             replay has no source for. Measured: 449508 vs 326548 "
              "bytes. Re-run with the")
        print("             --mods-root tmp/<name>/mods that play_record.sh prints.")
        return 1

    per = diff_by_chunk(played, replay)
    apu = per.get("APU", 0)
    guest = sum(v for k, v in per.items() if k in GUEST)
    mods = sum(v for k, v in per.items() if k in MODS)
    other = sum(v for k, v in per.items()
                if k not in GUEST and k not in MODS and k != "APU")
    total = sum(per.values())
    ok = not (guest or mods or other)

    print(f"state_check: {'MATCHES' if ok else 'DRIFTED'} -- frame {fa}, "
          f"{gap} frames past the anchor at {rec['anchor_frame']}, "
          f"{len(played)} bytes")
    print(f"             guest chunks {guest}   mod records {mods}   "
          f"other {other}   APU {apu}   total {total}")
    moved = [k for k, v in per.items() if v]
    if moved:
        print(f"             differing chunks: {' '.join(f'{k}={per[k]}' for k in moved)}")

    if apu and ok:
        print(f"             The APU's {apu} bytes differ and nothing else does:")
        print("             13, 14 and 14 on the three captures measured here, at the")
        print("             same gap. It is reported, not waived -- the APU is the one")
        print("             chunk no measurement in this project reads, and a change in")
        print("             this number would be the first sign of anything audio-side.")
        print("             Three captures is not a bound; see the module docstring.")

    if ok:
        print("             The replay IS the played machine at this frame: CPU, RAM,")
        print("             PPU and the mods' records all match byte for byte, so the")
        print("             game's RNG -- ordinary guest RAM -- is pinned, not merely")
        print("             hoped to line up.")
        return 0

    print()
    print("             The GUEST differs, so the replay is no longer the played run")
    print("             and nothing measured at it can be trusted. Two things this is")
    print("             NOT, because both are the mistakes this instrument is here to")
    print("             catch:")
    print(f"               - not a wrong frame: both states record frame {fa} above.")
    print("               - not a broken anchor: a save state IS the machine, so the")
    print("                 load put the replay exactly on this run's state. Verified")
    print("                 headlessly on this ROM: loading a frame-60 state and")
    print("                 running on is byte-identical to never stopping.")
    print("             What is left is the windowed/headless divergence AGENTS.md")
    print("             records as OPEN and unattributed -- measured on the sibling")
    print("             project, never attributed, and explicitly not inherited here as")
    print("             fact about this ROM. Do not guess at it from this output.")
    print("             And it is NOT a frame count you can look up. The one measured")
    print("             capture on this cart was CLEAN at 9 frames past its anchor, which")
    print("             is a fact about that run and nothing else: the onset depends on")
    print("             what the guest is doing when the two machines part company, and")
    print("             in the sibling project a scripted capture had drifted where a")
    print("             played session had not, at the same gap. Read this as a")
    print("             measurement of ONE run, not a verdict on the anchor.")
    print("             Lowering --probe will not reliably get you a MATCHES either: a")
    print("             state costs the window real frames to write (3 measured here),")
    print("             so the probe lands further out than you asked for. This tool")
    print("             measures the drift; how far an anchor holds is a separate")
    print("             measurement, not a setting.")
    return 1


if __name__ == "__main__":
    sys.exit(main())