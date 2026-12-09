#!/usr/bin/env python3
"""THE ORACLE for the expansion sweep: did the game produce a map row it had
not drawn yet?

Research section 22.12.  The game's own map expansion can be called through the
engine's isolated scope (the engine's cyc_mod.h: the machine is a scratch copy
and the scope end restores it bit for bit, so the guest never sees the call).
This tool answers the question that makes the sweep worth doing:

    a swept output that matches a row the game drew at a DIFFERENT camera
    position is the MAP AHEAD -- produced by the game's own decoder, so it
    cannot be wrong about the art.

The oracle is the frame log: every row the game ever drew, with the camera's
own variables ($31 the screen, $34 the camera's X, $36 the camera's Y) at the
time.

    ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --frames 3000 --input <vector> --ram-init zeros \\
        --frame-log-at mesen --frame-log tmp/flog.bin
    CRYS_WS_EXPAND=2400 CRYS_WS_EXPAND_OUT=tmp/sweep.txt \\
        ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --frames 2401 --input <vector> --ram-init zeros
    venv/bin/python3 tools/ws_expand_oracle.py tmp/flog.bin tmp/sweep.txt

The sweep's file has one line per call: the variable, its value, whether the
call returned, and the 32 bytes the expansion left in the $6000 window.
"""
import sys
from collections import defaultdict

import numpy as np

sys.path.insert(0, "tools/tas")
import cycframe

if len(sys.argv) < 3:
    print(__doc__)
    raise SystemExit(1)
FLOG, SWEEP = sys.argv[1], sys.argv[2]

# the oracle: every row the game ever drew, with the camera at the time
oracle = defaultdict(list)
for r in cycframe.records(FLOG, want=("frame", "ciram", "ram")):
    nt = np.frombuffer(r.ciram[:0x400], dtype=np.uint8)
    cam = (r.ram[0x31], r.ram[0x34], r.ram[0x36])
    for row in range(30):
        oracle[bytes(nt[row * 32:row * 32 + 32])].append((r.frame, row, cam))
print(f"the oracle: {len(oracle)} distinct rows")

rows = []
game = None
for line in open(SWEEP):
    f = line.split()
    if f[0] == "GAME":
        game = bytes(int(x, 16) for x in f[1:33])
        continue
    rows.append((int(f[0], 16), int(f[1], 16), int(f[2]),
                 bytes(int(q, 16) for q in f[3:35])))
print(f"{len(rows)} swept calls")

if game is not None and game in oracle:
    o = oracle[game]
    print(f"the game's own window is a row the game drew at frames "
          f"{sorted({fr for fr, r, c in o})[:6]} -- the routine is right")

byvar = defaultdict(list)
for v, x, ok, buf in rows:
    byvar[v].append((x, ok, buf))

print("\nper variable: the values that produced a row the game had not drawn "
      "yet")
for v in sorted(byvar):
    outs = defaultdict(list)
    for x, ok, buf in byvar[v]:
        outs[buf].append(x)
    ahead = [(k, xs) for k, xs in outs.items()
             if k != game and k in oracle]
    if not ahead:
        continue
    print(f"  ${v:02X}: {len(outs)} distinct outputs, {len(ahead)} of them are "
          f"rows the game drew")
    for k, xs in ahead[:6]:
        o = oracle[k]
        frames = sorted({fr for fr, r, c in o})
        cams = sorted({c for fr, r, c in o})
        print(f"       {len(xs):3d} values -> a row the game drew at frames "
              f"{frames[0]}..{frames[-1]}, camera {cams[:6]}")
        print(f"            the row: {' '.join(f'{b:02X}' for b in k[:16])} ...")
