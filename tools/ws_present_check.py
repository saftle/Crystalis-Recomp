#!/usr/bin/env python3
"""Presented-frame checks for the decode compositor.

    venv/bin/python3 tools/ws_present_check.py WIDE_DIR STOCK_DIR [frame ...]

WIDE_DIR holds presented wide frames (any aspect), STOCK_DIR the same
frames presented stock (256x240), named frame_<n>.png / <prefix>_<n>.png
style with the frame number as the last numeric group. Frames default
to the first five present in both dirs.

Checks per frame:
- centre 248x222 == stock frame cropped [8:256, 4:226], pixel-exact
  (the wide canvas is centred on the 248-wide crop; the centre slice
  here is the full 248 columns of the presented crop block)
- margin art coverage (playfield rows) west/east
- seam: boundary column diff vs interior column diffs (mean abs per channel)

Generalised from the tmp/ws-fix/decode_check.py used for the section
23.8 verification tables (hardcoded 21:9 dirs/widths there).
"""
import glob
import re
import sys

import numpy as np
from PIL import Image


def load(p):
    return np.asarray(Image.open(p).convert("RGB")).astype(np.int16)


def frame_index(path):
    m = re.search(r"_(\d+)\.png$", path)
    return int(m.group(1)) if m else None


def find(d, f):
    hits = [p for p in glob.glob(d + "/*.png") if frame_index(p) == f]
    return sorted(hits)[0] if hits else None


wide_dir, stock_dir = sys.argv[1], sys.argv[2]
want = [int(x) for x in sys.argv[3:]]
if not want:
    have = {frame_index(p) for p in glob.glob(wide_dir + "/*.png")}
    have &= {frame_index(p) for p in glob.glob(stock_dir + "/*.png")}
    want = sorted(x for x in have if x is not None)[:5]
# Centre placement differs by presentation path (248-block centred vs
# 256-native-block centred with the crop at +8); detect it from the
# first available frame pair by exact-match count.
x0 = None
for f in want:
    wp, sp = find(wide_dir, f), find(stock_dir, f)
    if not wp or not sp:
        continue
    wide0, stock0 = load(wp), load(sp)
    W0 = wide0.shape[1]
    ref0 = stock0[4:226, 8:256]
    cands = {(W0 - 248) // 2, (W0 - 256) // 2 + 8}
    x0 = max(cands, key=lambda c: int((wide0[:, c:c + 248] == ref0).all(axis=2).sum()))
    break
if x0 is None:
    sys.exit("no frame pair found")
print(f"centre offset x0={x0} (detected)")
for f in want:
    wp, sp = find(wide_dir, f), find(stock_dir, f)
    if not wp or not sp:
        print(f"f{f}: missing wide/stock frame")
        continue
    wide, stock = load(wp), load(sp)
    W = wide.shape[1]
    centre = wide[:, x0:x0 + 248]
    ref = stock[4:226, 8:256]
    same = int((centre == ref).all(axis=2).sum())
    tot = centre.shape[0] * centre.shape[1]
    backdrop = wide[-1, 0]
    art = (wide != backdrop).any(axis=2)
    rows = slice(8, 180)
    wl = art[rows, :x0].mean() if x0 else 0.0
    er = art[rows, x0 + 248:].mean() if W - x0 - 248 else 0.0
    col = np.abs(np.diff(wide[rows].astype(np.int32), axis=1)).mean(axis=(0, 2))
    seamL, seamR = col[x0 - 1], col[x0 + 247]
    interior = np.median(col)
    sub = wide[rows].astype(np.int32)
    artL = (wide[rows, x0 - 1] != backdrop).any(axis=1)
    artR = (wide[rows, x0 + 248] != backdrop).any(axis=1)
    sL = np.abs(sub[:, x0] - sub[:, x0 - 1]).mean(axis=1)
    sR = np.abs(sub[:, x0 + 248] - sub[:, x0 + 247]).mean(axis=1)
    intL = (np.abs(np.diff(sub[artL][:, x0:x0 + 248], axis=1)).mean(axis=(0, 2))
            if artL.any() else [0])
    intR = (np.abs(np.diff(sub[artR][:, x0 + 248:], axis=1)).mean(axis=(0, 2))
            if artR.any() else [0])
    print(f"f{f}: size={W}x{wide.shape[0]} centre {same}/{tot} "
          f"westArt={wl:.1%} eastArt={er:.1%} seamL={seamL:.1f} seamR={seamR:.1f} "
          f"medianColDiff={interior:.1f}")
    print(f"   art-row seams: L={sL[artL].mean() if artL.any() else 0:.1f} "
          f"(interior median {np.median(intL):.1f}, n={int(artL.sum())})  "
          f"R={sR[artR].mean() if artR.any() else 0:.1f} "
          f"(interior median {np.median(intR):.1f}, n={int(artR.sum())})")
