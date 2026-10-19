#!/usr/bin/env python3
"""Is a panning map's world wider than the nametable, or does the camera pan
across a fixed one?

    venv/bin/python3 tools/world_extent.py A.png B.png [--label "..."]

Prints the signed shift that best aligns B against A, and how much of the frame
agrees there. Two readings, and they mean opposite things:

    a clean peak at a shift equal to the camera delta
        The picture is the nametable shifted. The map is whatever the nametable
        holds -- one page, 32 columns -- and the camera is panning across it. The
        camera's own range says nothing about the world's size.

    no peak anywhere
        The picture is not the nametable shifted. Something is being rewritten as
        the camera moves, so the window is a window into a wider map and the
        camera's range is a lower bound on the world.

This is the question a blankness test cannot answer and a min/max cannot either.
`docs/research.md` 4.7 once read a camera range of [-7, 492) as a 499-column
world on the strength of the min and the max alone. It is not: the town is 256
columns and the camera wraps in it, and this is what proves it.
"""

import argparse
import sys

from PIL import Image
import numpy as np


def load(path):
    """The presented picture, cropped to the box the game draws inside.

    The crop is not cosmetic. An uncropped 256-wide frame has eight columns of
    PPU left-column fill at one edge and leftover tiling at the other, and
    neither shifts with the camera, so an uncropped comparison carries a
    constant error floor that a real peak has to clear.
    """
    a = np.asarray(Image.open(path).convert("RGB"), dtype=np.int16)
    return a[4:226, 8:248]


def score(a, b, d):
    """Fraction of pixels that differ between a[x] and b[x + d].

    d is signed and negative offsets are legal: the whole point is that the
    correct direction is not known in advance, and a one-sided search over
    positive shifts alone will miss a peak at a negative one. That mistake is
    what made this read as "no peak, so the world is wider" when the peak is at
    +40 and the camera moved -40.
    """
    lo_a, lo_b = max(0, -d), max(0, d)
    width = min(a.shape[1] - lo_a, b.shape[1] - lo_b)
    if width <= 0:
        return 1.0, 0
    aa, bb = a[:, lo_a:lo_a + width], b[:, lo_b:lo_b + width]
    diff = (np.abs(aa - bb).sum(axis=2) > 12)
    return diff.mean(), width


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a", help="screenshot at one camera position")
    ap.add_argument("b", help="screenshot at another")
    ap.add_argument("--label", default="", help="printed with the result")
    ap.add_argument("--max-shift", type=int, default=128)
    args = ap.parse_args()

    a, b = load(args.a), load(args.b)
    if a.shape != b.shape:
        print(f"world_extent: {args.a} is {a.shape}, {args.b} is {b.shape}; "
              "both must be the same size", file=sys.stderr)
        return 2

    rows = []
    for d in range(-args.max_shift, args.max_shift + 1):
        frac, width = score(a, b, d)
        if width:
            rows.append((frac, d, width))
    rows.sort()
    best_frac, best_d, best_w = rows[0]
    worst_frac = rows[-1][0]

    print(f"world_extent{': ' + args.label if args.label else ''}")
    print(f"  {args.a} vs {args.b}, cropped to {a.shape[1]}x{a.shape[0]}")
    print(f"  best  shift {best_d:+4d} px: {best_frac:6.2%} of {best_w * a.shape[0]} px differ")
    for frac, d, width in rows[1:4]:
        print(f"        shift {d:+4d} px: {frac:6.2%}")
    print(f"  worst shift: {worst_frac:.2%}")
    if best_frac > 0.10:
        print("  NO PEAK. The picture is not the nametable shifted, so the window is")
        print("  a window into a wider map and the camera range bounds the world.")
    else:
        print("  PEAKED. The picture is the nametable shifted, so the map is whatever")
        print("  the nametable holds and the camera is panning across it. A camera")
        print("  range wider than that map is the camera wrapping, not world.")
    return 0


if __name__ == "__main__":
    sys.exit(main())