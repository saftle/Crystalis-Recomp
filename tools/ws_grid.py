"""The whole capture as a grid, and the count of the frames that are not
widescreen.

"Widescreen" here means the margins carry the map.  The canvas is always the
same size now -- the width is asked for once -- so a frame is not widescreen
when the margins are bare: the world has nothing for them.

    usage: ws_grid.py <png glob> <out.png>

THE BACKDROP REFERENCE, and the geometry, are the same two things every other
instrument in this family has to get right:

  * the presented picture carries the CROP, so the native block in it is **248
    columns wide, not 256** -- the crop takes the native picture's own eight
    left fill columns out of the MIDDLE of a wide canvas.  The block starts at
    `(width - 248) // 2`, which is 135 at 21:9;
  * the backdrop is the game's palette entry 0, and the compositor fills the
    margin's status-bar band with it, so **the bottom-left pixel, one row up
    from the bottom, is always the backdrop**.  The obvious reference, the
    pixel at (2, 2), is in the west margin and becomes an art colour as soon
    as the margin has any art in it.
"""
import glob
import re
import sys
import numpy as np
from PIL import Image, ImageDraw

NATIVE_W = 248

pattern = sys.argv[1]
out = sys.argv[2]
COLS = 10
SCALE = 0.21

files = sorted(glob.glob(pattern), key=lambda p: int(re.findall(r'(\d+)', p.split('/')[-1])[-1]))
if not files:
    sys.exit("ws_grid: no frames match %r" % pattern)
tw = int(Image.open(files[0]).size[0] * SCALE)
th = int(Image.open(files[0]).size[1] * SCALE)
rows = (len(files) + COLS - 1) // COLS
sheet = Image.new('RGB', (tw * COLS, (th + 11) * rows), (18, 18, 18))
draw = ImageDraw.Draw(sheet)

wide = narrow = 0
for i, f in enumerate(files):
    n = int(re.findall(r'(\d+)', f.split('/')[-1])[-1])
    a = np.array(Image.open(f).convert('RGB')).astype(int)
    w = a.shape[1]
    if w < 300:
        continue
    back = a[-2, 0]
    art = (np.abs(a - back).sum(axis=2) > 0)
    pic0 = (w - NATIVE_W) // 2
    wm = int(art[:, 0:pic0].any(axis=0).sum())
    em = int(art[:, pic0 + NATIVE_W:].any(axis=0).sum())
    margin = max(wm, em)
    # the fill's band is 4 columns either side; more than that is map
    has_map = margin > 6
    if has_map:
        wide += 1
    else:
        narrow += 1
    im = Image.open(f).convert('RGB').resize((tw, th), Image.LANCZOS)
    cx, cy = (i % COLS) * tw, (i // COLS) * (th + 11)
    if not has_map:
        # mark the frames with no map: they are the ones to look at
        im = Image.blend(im, Image.new('RGB', (tw, th), (255, 0, 0)), 0.28)
    sheet.paste(im, (cx, cy + 11))
    draw.text((cx + 3, cy + 1), "%d" % n, fill=(230, 230, 230) if has_map else (255, 190, 190))
sheet.save(out)
print("wrote %s: %d frames, %d x %d" % (out, len(files), sheet.size[0], sheet.size[1]))
print("  frames with the map in the margins: %d" % wide)
print("  frames with BARE margins:           %d" % narrow)
