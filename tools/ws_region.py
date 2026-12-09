"""Direct check of one region against another.

The presented picture is one continuous strip of the map: the canvas column x
shows the map column (sx + x - 135) >> 3 (mod 64).  So the region of one
frame and the region of another that show the same map columns must show the
same art.

    usage: ws_region.py A.png A_x0 A_x1 B.png B_x0 B_x1 <sxA> <sxB>
"""
import sys
import numpy as np
from PIL import Image

a_p, a_x0, a_x1, b_p, b_x0, b_x1, sx_a, sx_b = sys.argv[1:9]
a_x0, a_x1, b_x0, b_x1 = int(a_x0), int(a_x1), int(b_x0), int(b_x1)
sx_a, sx_b = int(sx_a), int(sx_b)

A = np.array(Image.open(a_p).convert('RGB')).astype(np.int16)
B = np.array(Image.open(b_p).convert('RGB')).astype(np.int16)
NATIVE_X0 = 135


def mcol(x, sx):
    w = sx + x - NATIVE_X0 + 8
    return (w >> 3) & 63


ca = [mcol(x, sx_a) for x in range(a_x0, a_x1)]
cb = [mcol(x, sx_b) for x in range(b_x0, b_x1)]
print("%s[%d:%d] shows the map columns %d..%d" % (a_p.split('/')[-1], a_x0, a_x1, ca[0], ca[-1]))
print("%s[%d:%d] shows the map columns %d..%d" % (b_p.split('/')[-1], b_x0, b_x1, cb[0], cb[-1]))
if ca != cb:
    print("  THE TWO REGIONS ARE NOT THE SAME MAP COLUMNS -- pick different spans")
    sys.exit(1)

rows = min(A.shape[0], B.shape[0])
a = A[0:rows, a_x0:a_x1]
b = B[0:rows, b_x0:b_x1]
d = np.abs(a - b)
per_col = (d.max(axis=2) > 0).sum(axis=0)
print("  %d of %d pixels differ; per column: %s"
      % (int(per_col.sum()), rows * (a_x1 - a_x0),
         " ".join("%d:%d" % (ca[i], per_col[i]) for i in range(len(ca)))))
if per_col.sum():
    r = int(np.argmax((d.max(axis=2) > 0).sum(axis=0)))
    print("  the worst column is the map column %d; its row differences:" % ca[r])
    bad = np.where((d.max(axis=2) > 0).any(axis=1))[0]
    print("    the rows that differ: %d of %d, first %d last %d"
          % (len(bad), rows, bad[0], bad[-1]))
    print("    row %d: %s -> %s" % (bad[0], a[bad[0], r].tolist(), b[bad[0], r].tolist()))
