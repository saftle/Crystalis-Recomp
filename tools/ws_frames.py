"""What the margins do, frame by frame, over a whole walk.

For every presented frame: where the picture is, where the map's art reaches,
and how much of each margin has any in it.  The three questions the feature
has to answer -- does the margin join the picture, does it stay inside the
map, and does it flicker -- are all visible in this.

THE PICTURE'S PLACE IN THE PRESENTED FRAME.  The presented picture carries the
CROP, so the native block in it is **248 columns wide, not 256**: the crop takes
the native picture's own eight left fill columns out of the MIDDLE of a wide
canvas.  The block therefore starts at (width - 248) // 2, which is 135 at 21:9.
`(width - 256) // 2 + 8` is four columns too far right and cuts the margin
short -- and a margin that is four columns short looks like a margin with a
gap in it, which is not a thing this feature can have.

WHERE THE BACKDROP COLOUR COMES FROM, and why the obvious answer is wrong.
The backdrop is the game's palette entry 0, and the compositor fills the
margin's status-bar band with it -- the band is below the playfield, so the
margin has no map there and is backdrop whatever the map is doing.  **The
bottom-left pixel of the presented frame is therefore always the backdrop.**

The obvious reference, the pixel at (2, 2), is in the **west margin**, and the
moment the margin has any art in it that pixel becomes an art colour and every
backdrop column in the east margin reads as art.  A tool that reports the east
margin as full of art on a frame where it is empty looks exactly like a tool
that measured something, and it is the reason an extent table can come out
looking plausible and be wrong.
"""
import glob
import re
import sys
import numpy as np
from PIL import Image

NATIVE_W = 248


def backdrop(a):
    """The game's backdrop colour, from the margin's status-bar band."""
    return a[-2, 0]


def art_mask(a):
    """True where a pixel is not the backdrop."""
    return (np.abs(a - backdrop(a)).sum(axis=2) > 0)


def uniform_columns(a):
    """True for a column that is a single colour all the way down."""
    return (a == a[0:1, :]).all(axis=0).all(axis=1)


files = sorted(glob.glob(sys.argv[1]), key=lambda p: int(re.findall(r'(\d+)', p.split('/')[-1])[-1]))
first = int(sys.argv[2]) if len(sys.argv) > 2 else 0
last = int(sys.argv[3]) if len(sys.argv) > 3 else 10 ** 9

print("frame  canvas  the picture      the map's art      west  east   note")
for f in files:
    n = int(re.findall(r'(\d+)', f.split('/')[-1])[-1])
    if n < first or n > last:
        continue
    a = np.array(Image.open(f).convert('RGB')).astype(int)
    w = a.shape[1]
    if w < 300:
        if n % 100 == 0:
            print("  %5d  %4d   (the stock picture -- the camera is not panning)" % (n, w))
        continue
    pic0 = (w - NATIVE_W) // 2
    art = art_mask(a)
    uni = uniform_columns(a)
    # A column carries art if it is not the backdrop OR if it is not uniform.
    # The two disagree only for a column of map art that happens to be one
    # colour, and then the uniformity test is the conservative one.
    has_art = art.any(axis=0) | ~uni
    west = has_art[0:pic0]
    east = has_art[pic0 + NATIVE_W:w]
    cols = np.where(has_art)[0]

    # A frame with no art at all is a legitimate frame -- a fade, a black
    # screen -- and it is not an error. It used to crash here, on cols.min()
    # over an empty array, which is how a tool that reads a whole capture dies
    # on the first frame it has nothing to say about.
    if not len(cols):
        if n % 20 == 0:
            print("  %5d  %4d   %3d..%3d       (nothing at all)"
                  % (n, w, pic0, pic0 + NATIVE_W - 1))
        continue

    notes = []
    if cols.min() > pic0 - 1:
        notes.append("the west margin is empty")
    if cols.max() < pic0 + NATIVE_W - 1:
        notes.append("the east margin is empty")
    if cols.min() < pic0 - 1 and cols.max() > pic0 + NATIVE_W - 1:
        notes.append("both margins have art")
    note = ", ".join(notes)
    if n % 20 == 0:
        print("  %5d  %4d   %3d..%3d       %3d..%3d      %3d   %3d   %s"
              % (n, w, pic0, pic0 + NATIVE_W - 1, cols.min(), cols.max(),
                 int(west.sum()), int(east.sum()), note))
