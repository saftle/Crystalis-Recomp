"""Is the margin the RIGHT map, or stale pixels in the wrong place?

The whole presented picture is one continuous strip of the map: the canvas
column x shows the map column

    (sx + x - 135) >> 3      (mod 64)

and the pixel inside that column at (sx + x - 135) & 7.  So two canvas columns
from two different frames that land on the same map column and the same
sub-pixel offset MUST show the same art -- the machine drew it once.

Two allowances:

  * the vertical.  The map band and the status bar are separate scrolls, so
    only the map band is compared, and the two frames' vertical scroll has to
    agree (it does: the game does not move the camera vertically here).

  * a pixel offset.  The scroll register is not the art's position: the game
    sets the scroll in vblank, so a frame is drawn with the scroll the frame
    before it set, and the camera moves a pixel at a time.  The offset is a
    constant for a pair of frames, so it is searched for rather than assumed.

    usage: ws_overlap.py entry.png later.png <entry_sx> <later_sx>
"""
import sys
import numpy as np
from PIL import Image

entry_p, later_p = sys.argv[1], sys.argv[2]
entry_sx, later_sx = int(sys.argv[3]), int(sys.argv[4])
NATIVE_X0 = 135
MAP_ROWS = 192

entry = np.array(Image.open(entry_p).convert('RGB')).astype(np.int16)
later = np.array(Image.open(later_p).convert('RGB')).astype(np.int16)
e = entry[0:MAP_ROWS]
l = later[0:MAP_ROWS]
rows = MAP_ROWS


def cmap(x, sx):
    # The presented picture has the crop's eight columns (the PPU's left-column
    # fill) taken out of it, so the world pixel a canvas column names is eight
    # further on than the raw offset says. The same holds for the margin,
    # which is where those eight pixels went.
    w = sx + x - NATIVE_X0 + 8
    return (w >> 3) & 63, w & 7


def build(off):
    idx = {}
    for x in range(later.shape[1]):
        idx.setdefault(cmap(x - off, later_sx), []).append(x)
    return idx


def score(idx):
    differing = 0
    compared = 0
    for x in range(entry.shape[1]):
        key = cmap(x, entry_sx)
        for y in idx.get(key, []):
            differing += int((e[:, x] != l[:, y]).any(axis=1).sum())
            compared += rows
    return differing, compared


print("entry %s (sx %d)   later %s (sx %d)" % (entry_p.split('/')[-1], entry_sx,
                                               later_p.split('/')[-1], later_sx))
best = None
for off in range(-4, 5):
    d, c = score(build(off))
    if best is None or d < best[1]:
        best = (off, d, c)
off, differing, compared = best
print("  the art's pixel offset between the two frames: %+d" % off)

index = build(off)
per_column = {}
for x in range(entry.shape[1]):
    key = cmap(x, entry_sx)
    for y in index.get(key, []):
        n = int((e[:, x] != l[:, y]).any(axis=1).sum())
        per_column.setdefault(key[0], [0, 0])
        per_column[key[0]][0] += n
        per_column[key[0]][1] += rows

for mc in sorted(per_column):
    n, t = per_column[mc]
    print("  map column %2d: %5d of %5d pixels differ" % (mc, n, t))
print("  -> %d differing pixels over %d compared (%.1f%%)"
      % (differing, compared, 100.0 * differing / max(1, compared)))
