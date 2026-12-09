"""The whole game, and what the margins do.

Two things to measure, frame by frame:

  * IS THE MARGIN A MIRROR?  A margin that repeats the picture is a margin
    that has run off the end of the map and come back round. The test: does
    the margin's column at -k hold the same art as the picture's column at +k?

  * IS THE MARGIN EMPTY?  A margin with no art is a margin the world has
    nothing for: either the map ahead has not been drawn, or the world was
    just cleared and has not been rebuilt.

THE PICTURE'S PLACE IN THE PRESENTED FRAME.  The presented picture carries the
CROP, so the native block in it is **248 columns wide, not 256**: the crop takes
the native picture's own eight left fill columns out of the MIDDLE of a wide
canvas.  The block therefore starts at (width - 248) // 2, which is 135 at 21:9.
`(width - 256) // 2 + 8` is four columns too far right.

AND THE MARGINS ARE COLUMNS, NOT ROWS.  `art[:, a:b]` is a run of columns;
`art[a:b]` is a run of ROWS.  Getting that backwards measures the picture's
rows and reports the margin's art as zero on the east side for every frame,
which reads as a working instrument and is not one.
"""
import sys
import glob
import re
import numpy as np
from PIL import Image

NATIVE_W = 248
MAP_ROWS = 192

files = sorted(glob.glob(sys.argv[1]), key=lambda p: int(re.findall(r'(\d+)', p.split('/')[-1])[-1]))
print("%d frames" % len(files))

mirror = 0
empty = 0
seam = 0
total = 0
worst = []

for f in files:
    n = int(re.findall(r'(\d+)', f.split('/')[-1])[-1])
    a = np.array(Image.open(f).convert('RGB')).astype(np.int16)
    if a.shape[1] < 300:
        continue
    w = a.shape[1]
    pic0 = (w - NATIVE_W) // 2
    # The backdrop is the game's palette entry 0, and the compositor fills the
    # margin's status-bar band with it, so the bottom-left pixel of the
    # presented frame is always the backdrop.  The obvious reference, the
    # pixel at (2, 2), is in the WEST margin: it becomes an art colour as soon
    # as the margin has any art in it, and every backdrop column in the east
    # margin then reads as art.
    back = a[-2, 0]
    art = (np.abs(a - back).sum(axis=2) > 0)
    total += 1

    # the margin's columns, west and east
    west = art[:, 0:pic0]
    east = art[:, pic0 + NATIVE_W:w]
    if not west.any() and not east.any():
        empty += 1
        continue

    # the seam test: the margin's column against the picture's column on the
    # other side. A margin that reaches the seam and continues the picture's
    # art is a margin that is showing the SAME map column twice.
    for k in range(8, min(pic0, NATIVE_W), 8):
        col_w = west[:, pic0 - k - 8:pic0 - k]
        col_p = art[0:MAP_ROWS, pic0 + k:pic0 + k + 8]
        if not col_w.any():
            continue
        rows = min(col_w.shape[0], col_p.shape[0])
        if rows < 32:
            continue
        same = int((col_w[0:rows] == col_p[0:rows]).all(axis=1).sum())
        if same > rows * 0.9:
            mirror += 1
            worst.append((n, "mirror at -%d" % k))
            break

    # the seam itself: does the art reach the picture's edge on either side?
    for side, cols in (("west", west), ("east", east)):
        if not cols.any():
            continue
        idx = np.where(cols.any(axis=0))[0]
        touches = (idx.min() == 0) if side == "east" else (idx.max() == cols.shape[1] - 1)
        if touches:
            seam += 1
            break

print("  frames with an empty margin:      %d of %d" % (empty, total))
print("  frames where the margin MIRRORS:  %d of %d" % (mirror, total))
print("  frames whose margin reaches the seam: %d of %d" % (seam, total))
for w in worst[:10]:
    print("    frame %d: %s" % w)
