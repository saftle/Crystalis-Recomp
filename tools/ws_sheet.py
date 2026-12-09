"""A contact sheet of the walk, so the whole thing can be seen at once.

Every frame the walk presented, tiled, in order, with the frame number on it.
The margins' behaviour over the walk is the thing to look at: the map on the
side the camera came from, and the map it has not reached on the other.

    usage: ws_sheet.py <png glob> <out.png> [columns] [scale] [first] [last]
"""
import glob
import re
import sys
from PIL import Image, ImageDraw

pattern = sys.argv[1]
out = sys.argv[2]
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 2
scale = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
first = int(sys.argv[5]) if len(sys.argv) > 5 else 0
last = int(sys.argv[6]) if len(sys.argv) > 6 else 10 ** 9

files = sorted(glob.glob(pattern), key=lambda p: int(re.findall(r'(\d+)', p.split('/')[-1])[-1]))
files = [f for f in files
         if first <= int(re.findall(r'(\d+)', f.split('/')[-1])[-1]) <= last]
if not files:
    print("no frames")
    sys.exit(1)

tiles = []
for f in files:
    n = int(re.findall(r'(\d+)', f.split('/')[-1])[-1])
    im = Image.open(f).convert('RGB')
    if scale != 1.0:
        im = im.resize((max(1, int(im.width * scale)), max(1, int(im.height * scale))),
                       Image.LANCZOS)
    tiles.append((n, im))

w, h = tiles[0][1].size
label = 16 if scale == 1.0 else 12
rows = (len(tiles) + cols - 1) // cols
sheet = Image.new('RGB', (w * cols, (h + label) * rows), (24, 24, 24))
draw = ImageDraw.Draw(sheet)
for i, (n, im) in enumerate(tiles):
    cx, cy = (i % cols) * w, (i // cols) * (h + label)
    sheet.paste(im, (cx, cy + label))
    draw.text((cx + 6, cy + 3), "frame %d" % n, fill=(230, 230, 230))
sheet.save(out)
print("wrote %s: %d frames, %d x %d" % (out, len(tiles), sheet.size[0], sheet.size[1]))
