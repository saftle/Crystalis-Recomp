"""Where is the map column really?

The presented picture's canvas column x shows the nametable column that the
scroll names -- the reconstruction is exact against the machine's own
background, so the scroll's column IS the nametable's column.  What is not
known is which MAP column the game puts in the nametable: the map's column k
is at the nametable's column (k - base) mod 32 for some placement, and the
scroll's base only says where the camera is LOOKING.

So: measure it.  Two frames of the same static screen, taken with the camera
at different tiles, tell us the answer -- the map's art has to line up, and
the shift that makes it line up is the difference between the scroll and the
placement.

    usage: ws_placement.py A.png B.png <sxA> <sxB> [baseA] [baseB]
"""
import sys
import numpy as np
from PIL import Image

a_p, b_p = sys.argv[1], sys.argv[2]
sx_a, sx_b = int(sys.argv[3]), int(sys.argv[4])
base_a = int(sys.argv[5]) if len(sys.argv) > 5 else (sx_a >> 3)
base_b = int(sys.argv[6]) if len(sys.argv) > 6 else (sx_b >> 3)
NATIVE_X0 = 135
MAP_ROWS = 192

A = np.array(Image.open(a_p).convert('RGB')).astype(np.int16)
B = np.array(Image.open(b_p).convert('RGB')).astype(np.int16)


def xfor(mc, sx, base):
    """The canvas column showing this scroll-relative column (base + mc)."""
    off = mc * 8
    if off < 0 or off + 8 > 256:
        return None
    return NATIVE_X0 + off


print("A %s (sx %d, base %d)   B %s (sx %d, base %d)"
      % (a_p.split('/')[-1], sx_a, base_a, b_p.split('/')[-1], sx_b, base_b))
print("  the shift that makes the two frames' art line up:")

results = []
for delta in range(-24, 25):
    # A's scroll-relative column c should equal B's scroll-relative column
    # c + delta, if the game's placement differs from the scroll's by delta
    diff = 0
    n = 0
    for c in range(0, 32):
        # A's column c is at scroll column base_a + c; B's is at base_b + c'
        # and we want the map column base_a + c to be at B's scroll column
        # base_b + c + delta  (or the other way round)
        cb = c - delta
        xa = xfor(c, sx_a, base_a)
        xb = xfor(cb, sx_b, base_b)
        if xa is None or xb is None:
            continue
        a = A[0:MAP_ROWS, xa:xa + 8]
        b = B[0:MAP_ROWS, xb:xb + 8]
        diff += int((a != b).any(axis=2).sum())
        n += MAP_ROWS * 8
    if n:
        results.append((diff / n, delta, diff, n))

results.sort()
for frac, delta, diff, n in results[:6]:
    print("    delta %+3d tiles: %6.2f%% of the pixels differ (%d of %d)"
          % (delta, frac * 100, diff, n))
print("    ...")
for frac, delta, diff, n in results[-3:]:
    print("    delta %+3d tiles: %6.2f%% of the pixels differ" % (delta, frac * 100))
