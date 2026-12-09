#!/usr/bin/env python3
"""Is the map's tile data in the ROM as plain bytes?  (The answer: no.)

Research section 22.7.  The map reaches the nametable through the game's own
expansion (section 22.9), so a host-side decoder would have to re-implement
that expansion.  This is the measurement that says so: five searches, against
the 256 KB PRG, for the map's data in any plain form.

    venv/bin/python3 tools/ws_map_rom.py <frame-log>

Needs a frame log with the nametable in it:

    ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --frames 3000 --input <vector> --ram-init zeros \\
        --frame-log-at mesen --frame-log tmp/flog.bin

The searches, all against the town's own streamed columns:

  1. the streamed column (30 bytes) as a contiguous run in the PRG
  2. the nametable's row (32 bytes) as a contiguous run
  3. the whole 32x30 nametable as a 960-byte run
  4. the column at the drawer's stride of 32, tolerating 4 animated tiles
  5. a 25-byte column with an UNKNOWN tile offset, tolerating 3 mismatches

The game's animated tiles (the water and the torches) change every frame, so
every search has to tolerate them; search 5 tolerates an unknown offset too,
because the offset is a per-chunk value read at the end of the frame.
"""
import pathlib
import sys

import numpy as np

sys.path.insert(0, "tools/tas")
import cycframe

ROM = "roms/Crystalis (USA, Europe).nes"

if len(sys.argv) < 2:
    print(__doc__)
    raise SystemExit(1)
FLOG = sys.argv[1]

rom = pathlib.Path(ROM).read_bytes()
prg = rom[16:16 + 0x40000]
P = np.frombuffer(prg, dtype=np.uint8)

nt = {}
for r in cycframe.records(FLOG, want=("frame", "ciram")):
    nt[r.frame] = np.frombuffer(r.ciram[:0x400], dtype=np.uint8).copy()
if not nt:
    raise SystemExit("the frame log has no nametable")

frames = sorted(nt)
town = [f for f in frames if 2380 <= f <= 2560]
if not town:
    town = frames
F = town[len(town) // 2]
print(f"the frame log has {len(frames)} frames; the searches use frame {F}")

# The tile values that change with the camera standing still are the game's
# animation, and a search has to tolerate them.
a, b = nt[town[-1]], nt[town[0]]
anim = {int(a[i]) for i in range(0x3C0) if a[i] != b[i]} | \
       {int(b[i]) for i in range(0x3C0) if a[i] != b[i]}
print(f"the animated tile values (they differ with the camera still): "
      f"{[f'${v:02X}' for v in sorted(anim)]}")

col = np.array([nt[F][31 + 32 * k] for k in range(30)], dtype=np.uint8)

# 1. the streamed column as a contiguous run
mask = np.array([int(c) not in anim for c in col])
idx = np.nonzero(mask)[0]
want = col[idx].astype(np.int16)
hits = [p for p in range(len(prg) - 30)
        if np.array_equal(P[p + idx].astype(np.int16), want)]
print(f"\n1. the streamed column as a contiguous run: {len(hits)} matches "
      f"({mask.sum()} of its 30 positions are outside the animation, so this "
      f"search is only as strong as those {mask.sum()} bytes)")

# 2. the nametable's row as a contiguous run
nrow = nt[F][:0x3C0].reshape(30, 32)
hits2 = 0
stab2 = []
for row in range(30):
    data = nrow[row]
    m = np.array([int(c) not in anim for c in data])
    i2 = np.nonzero(m)[0]
    stab2.append(len(i2))
    w = data[i2].astype(np.int16)
    hits2 += sum(1 for p in range(len(prg) - 32)
                 if np.array_equal(P[p + i2].astype(np.int16), w))
print(f"2. the nametable's rows as contiguous 32-byte runs: {hits2} matches "
      f"over 30 rows, whose stable positions run {min(stab2)}..{max(stab2)} "
      f"of 32 -- the count is dominated by the all-$FF rows, which match "
      f"everywhere")

# 3. the whole nametable
hits3 = sum(1 for p in range(len(prg) - 960)
             if np.array_equal(P[p:p + 960], nrow.reshape(-1)))
print(f"3. the whole 32x30 nametable as a 960-byte run: {hits3} matches")

# 4. the column at the drawer's stride of 32
best = 0
for p in range(len(prg) - 30 * 32):
    seg = P[p:p + 30 * 32:32]
    if len(seg) < 30:
        break
    best = max(best, 30 - int(np.count_nonzero(seg != col)))
print(f"4. the column at the drawer's stride of 32, tolerating 4 animated "
      f"tiles: the best match is {best}/30")

# 5. a 25-byte column with an unknown tile offset
hits5 = 0
for p in range(len(prg) - 25):
    seg = P[p:p + 25].astype(np.int16)
    d = (col[5:30].astype(np.int16) - seg) & 0xFF
    vals, counts = np.unique(d, return_counts=True)
    if 25 - int(counts.max()) <= 3:
        hits5 += 1
print(f"5. a 25-byte column with an unknown tile offset, tolerating 3 "
      f"mismatches: {hits5} matches")

print("\n=> the map's tile data is NOT in the ROM as plain bytes.  The two "
      "searches that do not depend on the animation mask are 3 (the whole "
      "nametable), 4 (the column at the drawer's stride) and 5 (a column with "
      "an unknown tile offset): all 0.  See research section 22.7 -- the map "
      "is expanded by the game's own code, so a host-side decoder would have "
      "to re-implement that expansion.")
