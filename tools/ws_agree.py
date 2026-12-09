"""The margin against the centre, over a whole run.

The margin and the middle of the picture are the same map.  So a column of the
margin of one frame and the column of the centre of another that name the
same map column must show the same art.

Which frame names the same map column is not a matter of guessing: the margin
reaches about 135 pixels either side of the camera, so the other frame is the
one in which the camera had moved that far, and the scroll trace says where
the camera was.

    usage: ws_agree.py <png glob> <scroll csv>
"""
import sys
import glob
import re
import numpy as np
from PIL import Image

MAP_ROWS = 192
REACH = 135          # the margin's reach, in pixels

files = sorted(glob.glob(sys.argv[1]), key=lambda p: int(re.findall(r'(\d+)', p.split('/')[-1])[-1]))

scroll = {}
for line in open(sys.argv[2]).read().split("\n")[1:]:
    f = line.split(",")
    if len(f) >= 3:
        scroll[int(f[0])] = (int(f[1]) + int(f[2])) // 2

by_frame = {}
for f in files:
    n = int(re.findall(r'(\d+)', f.split('/')[-1])[-1])
    by_frame[n] = f

good = bad = 0
worst = []
for n, fa in by_frame.items():
    s0 = scroll.get(n)
    if s0 is None:
        continue
    # the frame in which the camera had walked the margin's reach west, so the
    # margin's columns are in that frame's picture
    for target in ((s0 - REACH) & 511, (s0 + REACH) & 511):
        cands = [m for m, sm in scroll.items()
                 if m != n and min((sm - target) & 511, (target - sm) & 511) <= 8]
        if not cands:
            continue
        m = min(cands, key=lambda x: (min((scroll[x] - target) & 511,
                                           (target - scroll[x]) & 511), abs(x - n)))
        if m <= n:
            continue
        fb = by_frame.get(m)
        if fb is None:
            continue
        a = np.array(Image.open(fa).convert('RGB')).astype(np.int16)
        b = np.array(Image.open(fb).convert('RGB')).astype(np.int16)
        if a.shape[1] < 300 or b.shape[1] != a.shape[1]:
            continue
        # The presented picture carries the crop, so the native block in it is
        # 248 columns wide, not 256: the crop takes the native picture's own
        # eight left fill columns out of the MIDDLE of a wide canvas. The block
        # starts at (width - 248) // 2 -- 135 at 21:9. The old figures here put
        # it four columns too far right.
        pa = (a.shape[1] - 248) // 2
        pb = (b.shape[1] - 248) // 2
        # the shift between the two pictures is the camera's movement
        shift = s0 - scroll[m]
        if shift > 256:
            shift -= 512
        elif shift < -256:
            shift += 512
        diff = n = 0
        for x in list(range(0, pa, 8)) + list(range(pa + 248, a.shape[1], 8)):
            y = x + shift
            if y < pb or y >= pb + 248:
                continue
            for k in range(8):
                if x + k >= a.shape[1] or y + k >= b.shape[1]:
                    break
                diff += int((a[0:MAP_ROWS, x + k] != b[0:MAP_ROWS, y + k]).any(axis=1).sum())
            n += MAP_ROWS * 8
        if n < MAP_ROWS * 8 * 4:
            continue
        frac = diff / n
        if frac < 0.05:
            good += 1
        else:
            bad += 1
            worst.append((n, round(frac * 100, 1), shift))
        break

print("%d frame pairs compared" % (good + bad))
print("  the margin AGREES with the picture:      %d" % good)
print("  the margin DISAGREES with the picture:    %d" % bad)
for w in sorted(worst)[:20]:
    print("    frame %d: %.1f%% of the margin's pixels differ, the camera moved %d px" % w)
