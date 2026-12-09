"""Dump the same map column from two frames, side by side and magnified.

    usage: ws_strip.py A.png B.png <sxA> <sxB> <mapcol0> <mapcol1>
"""
import sys
import numpy as np
from PIL import Image

a_p, b_p = sys.argv[1], sys.argv[2]
sx_a, sx_b = int(sys.argv[3]), int(sys.argv[4])
mc0, mc1 = int(sys.argv[5]), int(sys.argv[6])
# The presented picture carries the crop, so the native block in it is 248
# columns wide, not 256: the crop takes the native picture's own eight left
# fill columns out of the MIDDLE of a wide canvas. The block starts at
# (width - 248) // 2 -- 135 at 21:9 -- and the map column a presented column
# names is (sx + x - 127) >> 3. The old figure here was off by one whole TILE.
NATIVE_X0 = 135
SCALE = 6
MAP_ROWS = 192

A = np.array(Image.open(a_p).convert('RGB'))
B = np.array(Image.open(b_p).convert('RGB'))


def xfor(mc, sx):
    """The canvas column of this map column, at this frame."""
    for x in range(A.shape[1]):
        if ((sx + x - NATIVE_X0 + 8) >> 3) & 63 == mc:
            return x
    return None


strip_a, strip_b = [], []
for mc in range(mc0, mc1 + 1):
    xa, xb = xfor(mc, sx_a), xfor(mc, sx_b)
    if xa is None or xb is None:
        print("  map column %d: not in both frames (A %s, B %s)" % (mc, xa, xb))
        continue
    strip_a.append(A[0:MAP_ROWS, xa:xa + 1])
    strip_b.append(B[0:MAP_ROWS, xb:xb + 1])

sa = np.concatenate(strip_a, axis=1)
sb = np.concatenate(strip_b, axis=1)
gap = np.full((MAP_ROWS, 6, 3), 255, np.uint8)
out = np.concatenate([sa, gap, sb], axis=1)
out = np.repeat(np.repeat(out, SCALE, axis=0), SCALE, axis=1)
Image.fromarray(out).save('tmp/ws-test/strip.png')
print("wrote tmp/ws-test/strip.png : the map columns %d..%d, A on the left, B on the right"
      % (mc0, mc1))
