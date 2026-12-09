"""The seam test.

The widescreen picture is [left margin][native picture][right margin].  The
margin's last column and the native picture's first column are ADJACENT map
columns, so the art must continue across that boundary.  If the world's
placement is wrong, the margin shows a map column that is not the neighbour
of the picture's first column, and the boundary shows as a visible step.

So: measure how different each pair of adjacent columns is, over the whole
picture, and see whether the seam is an outlier.  A seam that looks like every
other column boundary is a seam that is not there.
"""
import sys
import numpy as np
from PIL import Image

path = sys.argv[1]
native_x0 = int(sys.argv[2]) if len(sys.argv) > 2 else 135
# native_x1 is EXCLUSIVE: the native block is native_x0..native_x1-1, and the
# picture|margin boundary is the column difference at native_x1 - 1.
native_x1 = int(sys.argv[3]) if len(sys.argv) > 3 else 383

a = np.array(Image.open(path).convert('RGB')).astype(np.int16)
h, w = a.shape[:2]
if a.shape[2] == 3:
    a = a.sum(axis=2)          # luminance-ish; the exact weights do not matter
else:
    a = a[:, :, 0] + a[:, :, 1] + a[:, :, 2]

# the difference between adjacent columns, per boundary x (x and x+1)
d = np.abs(a[:, 1:] - a[:, :-1]).mean(axis=0)

# the game's own boundaries are the tile boundaries: 8 px apart
seam = native_x0 - 1
print("%s: %d wide, the native picture at %d..%d" % (path, w, native_x0, native_x1 - 1))
print("  the seam is the boundary at x=%d (margin | picture)" % seam)
print("  the boundary at x=%d (picture | margin)" % (native_x1 - 1))

# the distribution of the differences, over the tile boundaries only
tile = np.array([d[x] for x in range(0, len(d), 8)])
print("  tile boundaries: median %.2f  mean %.2f  p90 %.2f  max %.2f"
      % (np.median(tile), tile.mean(), np.percentile(tile, 90), tile.max()))

for label, x in (("margin | picture", seam), ("picture | margin", native_x1 - 1)):
    if 0 <= x < len(d):
        rank = (tile < d[x]).sum()
        print("  %-16s x=%-4d diff %7.2f   %d of %d tile boundaries are smaller"
              % (label, x, d[x], rank, len(tile)))
        print("      the 12 boundaries around it: %s"
              % " ".join("%.0f" % d[k] for k in range(max(0, x - 6), min(len(d), x + 6))))
