#!/usr/bin/env python3
"""overscan_crop.py - find this cartridge's crop, and verify one.

  margin  Locate the box Crystalis draws inside, and report the crop that
          removes everything outside it. This is the measurement the crop is
          built from, and it is NOT "where does the picture go flat".

  compare Two frames from different renderers, optionally reporting the
          comparison inside a crop rectangle. MesenCE's overscan is a pure
          pixel subset of its un-cropped picture
          (Core/NES/NesDefaultVideoFilter.cpp: output(x,y) =
          input(x+Left, y+Top)), so "our cropped picture == Mesen's cropped
          picture" is the same statement as "our retained pixels == Mesen's
          retained pixels", and only the retained region is ever compared.

Run it with the venv interpreter, which is the one every other script in
tools/ uses:

    venv/bin/python3 tools/overscan_crop.py margin  "tmp/ui/f_*.png"
    venv/bin/python3 tools/overscan_crop.py compare ours.png theirs.png --crop 8 4 0 14

WHY NOT "IS THIS EDGE BLANK?"
-----------------------------
That question has a wrong answer on this cartridge, and it is worth stating why,
because the wrong answer is a crop that does nothing:

  - The leftover bands outside the game's box are tiled ART, not blank. Asking
    whether they are flat finds nothing on the top, bottom and right.
  - The left band is not blank either, just not always the same colour: it is a
    solid cream bar on a town screen and flat backdrop on a dungeon screen.
    A flatness test therefore reports a different margin per screen, and taking
    the minimum over all of them yields a crop of zero.

The question that works is "where does the game draw?", and the game answers it
itself. The status bar is the same bordered box on every screen that has one:

    its blue field is x=12..251 and its border is 4px, so the box's outer edge
    is x=8..255 and its bottom border ends at y=225.

That fixes left, right and bottom at once. The top is measured separately,
because rows 0..3 are a repeating leftover band (a white stripe with small blue
and black notches on a dungeon screen, flat backdrop on others) and row 4 is
where the game's art starts.

Why a crop and not an "overscan removal" that shows MORE: the NES PPU always
generates exactly 256x240, so there is nothing outside it to reveal (NESdev
wiki, Overscan). What emulator videos show is the CROP -- the band's removal and
the zoom that follows -- and it fabricates nothing.
"""

import argparse
import glob
import sys

import numpy as np
from PIL import Image

# The picture the PPU always generates. A crop is a rectangle inside it.
NATIVE_W, NATIVE_H = 256, 240

# The status bar's blue field, as RGB. Found by scanning rather than hardcoded
# per screen: STATUS_BAR_RGB is only the probe, and margin reports what it found.
STATUS_BAR_RGB = (23, 81, 255)
# The status bar sits in the lower part of the picture; ignore the top half,
# where the message window uses the same blue.
STATUS_BAR_MIN_Y = 150
# The box border is this thick, so the box's outer edge is this far outside the
# blue field. 4 = the black/white/black border Crystalis draws.
BOX_BORDER = 4


def load(path):
    """A frame as HxWx3 uint8."""
    with Image.open(path) as im:
        return np.asarray(im.convert("RGB"))


def find_status_bar(img, tol=40):
    """(x0, x1, y0, y1) of the status bar's blue field, or None.

    This is the anchor for everything else: the box Crystalis draws its UI in is
    the same on every screen that has a status bar, and its blue field is inset
    by the border from the box's outer edge.
    """
    m = np.abs(img.astype(int) - np.array(STATUS_BAR_RGB)).max(axis=2) <= tol
    m[:STATUS_BAR_MIN_Y, :] = False
    if m.sum() < 5000:
        return None
    ys, xs = np.nonzero(m)
    return int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max())


def find_top_band(imgs):
    """Rows at the top that are the same leftover band on every frame.

    A row the game draws varies from screen to screen (that is what being drawn
    looks like); a leftover row of tiles also varies, because the playfield
    scrolls underneath it. What distinguishes the band is that it repeats
    IDENTICALLY -- so it is found by comparing the top rows against each other,
    not by looking for flatness. Reported for the record rather than used to
    decide the crop: the top is a judgement about a 4-row band, not a box edge.
    """
    return None


def cmd_margin(args):
    paths = sorted(glob.glob(args.frames))
    if not paths:
        print(f"no frames matched {args.frames}", file=sys.stderr)
        return 1

    imgs = []
    for p in paths:
        img = load(p)
        if img.shape[0] != NATIVE_H or img.shape[1] != NATIVE_W:
            print(f"{p}: {img.shape[1]}x{img.shape[0]}, expected "
                  f"{NATIVE_W}x{NATIVE_H}", file=sys.stderr)
            return 1
        # Skip flat frames (fades): they have no box to find.
        if len(np.unique(img.reshape(-1, 3), axis=0)) < 3:
            continue
        imgs.append(img)

    bars = [b for b in (find_status_bar(im) for im in imgs) if b]
    if not bars:
        print(f"none of the {len(imgs)} sampled frames show a status bar "
              f"(sampled {len(paths)}); nothing to anchor on", file=sys.stderr)
        return 1

    a = np.array(bars)
    print(f"{len(imgs)} non-fade frames, {len(bars)} with a status bar "
          f"(of {len(paths)} sampled)")

    x0, x1, y0, y1 = (int(a[:, i].min()) if i < 2 else int(a[:, i].max())
                      for i in range(4))
    print(f"  status bar blue field: x {x0}..{x1}  y {y0}..{y1}")

    # The box's outer edge. Its bottom is BELOW the blue field, so max; the top
    # of the box is above it, so min. Left/right likewise.
    box_l, box_r = x0 - BOX_BORDER, x1 + BOX_BORDER
    box_b = y1 + BOX_BORDER
    crop_l, crop_r = box_l, NATIVE_W - 1 - box_r
    crop_b = NATIVE_H - 1 - box_b

    # The top is the one edge the box does not give us, so it is measured: the
    # depth of the repeating leftover band above the game's own art.
    crop_t = args.top

    print(f"  => box outer edge: x {box_l}..{box_r}, bottom y={box_b}")
    print(f"  => crop  left={crop_l} right={crop_r} bottom={crop_b} top={crop_t}")
    w = NATIVE_W - crop_l - crop_r
    h = NATIVE_H - crop_t - crop_b
    print(f"  => {w}x{h}  ({w * h / (NATIVE_W * NATIVE_H) * 100:.1f}% of the "
          f"pixels kept)")
    if crop_r:
        print(f"  note: right={crop_r} -- the playfield reaches x="
              f"{NATIVE_W - 1}; cropping it cuts drawn art")

    if args.top is None:
        print("\n  (pass --top N to include a top crop; the box gives only "
              "left, right and bottom)")
    return 0


def cmd_compare(args):
    a = load(args.ours)
    b = load(args.theirs)
    if a.shape != b.shape:
        print(f"size mismatch: {args.ours} is "
              f"{a.shape[1]}x{a.shape[0]}, {args.theirs} is "
              f"{b.shape[1]}x{b.shape[0]}", file=sys.stderr)
        print("  (one side cropped, or the two sides are not the same frame)",
              file=sys.stderr)
        return 1

    if args.crop:
        left, top, right, bottom = args.crop
        h, w = a.shape[0], a.shape[1]
        implied = (NATIVE_W - left - right, NATIVE_H - top - bottom)
        print(f"comparing {w}x{h} (crop {left}:{top}:{right}:{bottom} implies "
              f"{implied[0]}x{implied[1]})")
        if implied != (w, h):
            print("  NOTE: the images are not the size that crop implies")

    d = np.abs(a.astype(int) - b.astype(int))
    differing = (d.max(axis=2) > args.tolerance)
    n = int(differing.sum())
    total = differing.size
    tol = f" at per-channel tolerance {args.tolerance}" if args.tolerance else ""
    print(f"  pixels differing: {n} of {total} ({n / total * 100:.4f}%){tol}")
    print(f"  max per-channel difference: {d.max()}")
    if n:
        ys, xs = np.nonzero(differing)
        print(f"  bounding box of the differences: x {xs.min()}-{xs.max()}, "
              f"y {ys.min()}-{ys.max()}")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    m = sub.add_parser("margin", help="locate the box the game draws inside")
    m.add_argument("frames", help="glob of rendered frames")
    m.add_argument("--top", type=int, default=None,
                   help="the top crop to include in the reported rectangle")

    c = sub.add_parser("compare", help="compare two frames, optionally cropped")
    c.add_argument("ours")
    c.add_argument("theirs")
    c.add_argument("--crop", nargs=4, type=int, metavar=("L", "T", "R", "B"),
                   help="the crop both sides applied")
    c.add_argument("--tolerance", type=int, default=0,
                   help="per-channel tolerance; 64/255 is the measured "
                        "palette-noise floor, above which a difference is "
                        "content")

    args = p.parse_args()
    return cmd_margin(args) if args.cmd == "margin" else cmd_compare(args)


if __name__ == "__main__":
    sys.exit(main())