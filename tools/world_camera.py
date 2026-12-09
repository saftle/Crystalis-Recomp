#!/usr/bin/env python3
"""Where does the CAMERA go, in both axes, and does the picture follow it?

    venv/bin/python3 tools/world_camera.py --chain A.png B.png C.png ...
    venv/bin/python3 tools/world_camera.py REF.png MOVING.png ...

`world_extent.py` answers the horizontal question only, and was written before
anyone had a capture in which the map panned vertically. This is the same test
with the second axis added, and it measures the CAMERA rather than the nametable.

Two modes, and the difference matters:

  --chain   measure each frame against the PREVIOUS one and accumulate. This is
            the mode for a walk. Consecutive frames overlap almost completely,
            so the template is large and the per-step shift is small -- the
            evidence is strongest exactly where it is used.

  default   measure every frame against one fixed reference. Simple, but the
            further apart two frames are the smaller the overlap and the weaker
            the result, so a large pan is measured worst. Use --chain if you can.

Read the output two ways:

  every frame peaks and the offsets form a smooth walk
      The picture is one world being panned across. The RANGE OF THE OFFSETS
      is the world's extent, measured from the machine's own pictures rather
      than inferred from a scroll register -- which is how research.md 4.8
      mistakes 2 and 3 were made.

  a frame reports no match
      That frame is not the same world: another screen, a transition, a menu or
      a wipe. The frame where it happens is the one to look at.

METHOD, and the two ways the first two versions were wrong:

1. SSD over the frames' overlap, divided by the overlap area, is NOT a valid
   score. A mean error over a quarter of the picture -- even a quarter that is
   flat sky -- beats a mean error over all of it, so every search ran to its
   boundary and reported the largest shift with "100% agreement". It agreed,
   because it was comparing six pixels.

2. So the comparison set is FIXED: a template is cut from one frame and
   searched for in the other, and every shift scores the same pixels. The
   achievable range is then whatever the template's margin allows, and the
   template size is the primitive -- deriving the template from the requested
   range instead is what produced a 24x24 template and an overlap of 0%.

Frames are compared over the game's own 248x222 box (research.md 4.4): the eight
left columns are the PPU's left-column fill and the bottom fourteen are leftover
tiling, neither of which shifts with the camera. Capture scale is detected, not
assumed -- see load().

Tested against a known positive and a known negative before being trusted; see
tools/README.md.
"""

import argparse
import csv
import os
import sys

from PIL import Image
import numpy as np

# The game's drawn box, from docs/research.md 4.4: left 8, right 0,
# top 4, bottom 14 of the 256x240 picture.
BOX_L, BOX_R, BOX_T, BOX_B = 8, 0, 4, 14

# Presented sizes this project can actually produce, as (width, height) at scale 1.
# 256x240 is the stock PPU picture; 248x222 is the crop (research.md 4.4); the rest
# are the engine's own rounded aspect widths against 222 rows (research.md 4.9).
# A capture is one of these times an integer scale -- the window's CRYS_SCALE.
NATIVE_SIZES = {
    (256, 240),   # stock, uncropped
    (248, 222),   # overscan crop
    (394, 222),   # 16:9 on the crop
    (518, 222),   # 21:9 on the crop
    (790, 222),   # 32:9 on the crop
    (426, 240),   # 16:9 on the stock picture
    (560, 240),   # 21:9 on the stock picture
    (854, 240),   # 32:9 on the stock picture
}


def load(path, scale_override=None):
    """(luma, scale) for the picture, cropped to the box the game draws inside.

    SCALE IS DETECTED, NOT ASSUMED, AND AN UNRECOGNISED SIZE IS AN ERROR.

    `play_record.sh`'s CRYS_SCALE writes the window's own scale into the capture,
    so a CRYS_SCALE=2 capture is 512x480 rather than 256x240 and every distance
    below would be wrong by exactly that factor -- silently, because the search
    still returns a plausible number in the wrong units. A tool that hardcodes
    256x240 and is fed a 2x capture does not fail; it reports twice the distance.

    The obvious detection -- `s = w // 256 if w % 256 == 0 else 1` -- is wrong in
    a way that matters here, because this project presents sizes that are not
    multiples of 256: the crop alone is 248x222, and a widescreen canvas is
    394 / 518 / 790 (research.md 4.4, 4.9). Every one of those silently became
    1x -- right by luck at 1x, and wrong by 2x on the same capture taken at
    CRYS_SCALE=2. An earlier version of this docstring claimed the opposite
    failure ("a CRYS_SCALE=2 capture is 504x462"); measured on 773 real frames it
    is 512x480, which the old rule handled correctly. The invented failure mode
    is what let the real one sit there.

    So the native size is looked up rather than guessed, from the presented sizes
    this project can actually produce, and an unknown one REFUSES. `--scale` is
    the override. A loud failure costs one command; a silent factor of two
    reports a world twice the right size and looks like a measurement.

    Luma rather than RGB: SSD over three channels triples the work and
    correlates the channels, so it changes the ranking by counting colour
    differences three times over.
    """
    im = Image.open(path)
    if im.mode != "RGB":
        im = im.convert("RGB")
    a = np.asarray(im, dtype=np.float64)
    if a.ndim == 2:
        a = np.repeat(a[:, :, None], 3, axis=2)
    h, w = a.shape[:2]
    if w < 200 or h < 200:
        raise SystemExit(f"world_camera: {path} is {w}x{h}, too small to be a picture")

    if scale_override is not None:
        s = int(scale_override)
        if s < 1 or w % s or h % s:
            raise SystemExit(f"world_camera: --scale {s} does not divide {w}x{h}")
    else:
        s = 0
        for n in (4, 3, 2, 1):
            if w % n == 0 and h % n == 0 and (w // n, h // n) in NATIVE_SIZES:
                s = n
                break
        if not s:
            raise SystemExit(
                f"world_camera: {path} is {w}x{h}, which is not a native presented "
                f"size at any integer scale. Known native sizes are "
                f"{sorted(NATIVE_SIZES)}; pass --scale if this is something else. "
                f"Refusing rather than assuming, because a wrong scale here reports "
                f"a world the wrong size and it looks like a measurement.")

    y = 0.299 * a[:, :, 0] + 0.587 * a[:, :, 1] + 0.114 * a[:, :, 2]
    return y[BOX_T * s:h - BOX_B * s, BOX_L * s:w - BOX_R * s], s


def _window_sums(A, B):
    """Sum over every placement of template A inside B.

    M[i, j] == sum_{p,q} A[p,q] * B[i+p, j+q], shape (len(B)-Th+1, ...).
    Linear, not circular, so no shift can silently fold around the edge.
    """
    Th, Tw = A.shape
    H, W = B.shape
    SH, SW = Th + H - 1, Tw + W - 1
    out = np.fft.irfft2(np.conj(np.fft.rfft2(A, s=(SH, SW)))
                        * np.fft.rfft2(B, s=(SH, SW)), s=(SH, SW))
    return out[:H - Th + 1, :W - Tw + 1]


def best_shift(ref, mov, frac):
    """(dx, dy, rmse, overlap) minimising SSD, in PIXELS. TEMPLATE MATCHING.

    `frac` is the template as a fraction of each dimension, so the searchable
    range is the remaining margin either way.

    Two details that each produced a confidently wrong answer before:

    * The template is cut from the CENTRE of `ref` and searched in a zero-padded
      `mov`. Cutting it from the top-left instead makes every reachable
      placement a NON-NEGATIVE offset, so a camera walking left is unreachable
      by construction -- the search simply saturates at zero shift and reports
      "no movement".

    * The returned offset is the template's placement, minus the half-template
      pad. Subtracting the template's CENTRE instead -- which looks like the
      same correction -- turns a frame compared against ITSELF into a non-zero
      shift, and a self-comparison returning a shift is the cheapest possible
      proof that the index arithmetic is wrong.

    dx/dy are how far the CONTENT moved right/down, so a camera walking right
    gives a NEGATIVE dx.
    """
    if ref.shape != mov.shape:
        raise SystemExit("world_camera: frame shapes differ, the capture is not one scale")
    H, W = mov.shape
    Th = int(H * frac) & ~1
    Tw = int(W * frac) & ~1
    if Th < 32 or Tw < 32:
        raise SystemExit(f"world_camera: template {Tw}x{Th} is too small to mean anything")
    cy0, cx0 = (H - Th) // 2, (W - Tw) // 2
    A = np.ascontiguousarray(ref[cy0:cy0 + Th, cx0:cx0 + Tw])
    py, px = Th // 2, Tw // 2
    B = np.zeros((H + Th, W + Tw))
    B[py:py + H, px:px + W] = mov
    ones = np.ones((Th, Tw))

    sse = ((A * A).sum() + _window_sums(ones, B * B) - 2.0 * _window_sums(A, B))
    sse = np.maximum(np.real(sse), 0.0)

    # TIE-BREAK, and it is not cosmetic. Large flat regions of a NES picture --
    # sky, a status bar, a wall -- score identically at many placements, so
    # argmin returns whichever comes first in raster order and reports a shift
    # of 37,33 for a frame compared against ITSELF. Prefer the smallest shift
    # that explains the data equally well: it is Occam's razor applied to an
    # estimator, and it makes "a frame against itself is exactly 0,0" true,
    # which is the cheapest available proof the index arithmetic is right.
    best = float(sse.min())
    ys, xs = np.mgrid[0:sse.shape[0], 0:sse.shape[1]]
    cost = (np.abs(xs - px) + np.abs(ys - py)).astype(np.float64)
    near = sse <= best * 1.02 + 1e-9
    masked = np.where(near, cost, np.inf)
    j = int(np.argmin(masked))
    dy, dx = np.unravel_index(j, sse.shape)
    rmse = float((sse.ravel()[j] / (Th * Tw)) ** 0.5)
    # The placement index is the PAD offset PLUS the template's own position
    # inside the frame. Dropping cx0/cy0 -- which looks like the same
    # correction as dropping the pad -- leaves a constant bias of one
    # template-centre per step, which a chain accumulates without limit: a
    # 75px bias over 100 steps is a 3750-column drift that reads as an
    # extremely wide world. The self-test is what catches it.
    return (int(dx) - px - cx0, int(dy) - py - cy0, rmse,
            float((Th * Tw) / float(H * W)))


def fkey(p):
    d = "".join(c for c in os.path.basename(p) if c.isdigit())
    return int(d) if d else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("frames", nargs="+")
    ap.add_argument("--chain", action="store_true",
                    help="frame-to-frame, accumulated. Use for a camera walk.")
    ap.add_argument("--ref", help="reference frame (default: the first given)")
    ap.add_argument("--frac", type=float, default=0.70,
                    help="template as a fraction of each dimension; larger means a "
                         "smaller searchable range (default 0.70)")
    ap.add_argument("--max-rmse", type=float, default=40.0,
                    help="per-pixel RMSE above which a frame is 'no match' (default 40)")
    ap.add_argument("--scale", type=int,
                    help="capture scale, if it is not one of the known presented sizes "
                         "times an integer. Detection refuses rather than guessing.")
    ap.add_argument("--csv")
    ap.add_argument("--label", default="")
    args = ap.parse_args()

    frames = sorted(args.frames, key=fkey)
    if not args.chain:
        ref_path = args.ref or frames[0]
        if ref_path not in frames:
            frames = [ref_path] + frames

    rows = []
    scale = 1
    if args.chain:
        ax = ay = 0
        prev, scale = load(frames[0], args.scale)
        rows.append((fkey(frames[0]), frames[0], 0, 0, 0.0, 1.0))
        for p in frames[1:]:
            cur, s2 = load(p, args.scale)
            if s2 != scale:
                raise SystemExit(f"world_camera: {p} is {s2}x, not one scale")
            dx, dy, rmse, ov = best_shift(prev, cur, args.frac)
            ax += dx // scale
            ay += dy // scale
            rows.append((fkey(p), p, ax, ay, rmse, ov))
            prev = cur
    else:
        ref, scale = load(ref_path, args.scale)
        for p in frames:
            cur, s2 = load(p, args.scale)
            if s2 != scale:
                raise SystemExit(f"world_camera: {p} is {s2}x, not one scale")
            dx, dy, rmse, ov = best_shift(ref, cur, args.frac)
            rows.append((fkey(p), p, dx // scale, dy // scale, rmse, ov))

    if args.csv:
        with open(args.csv, "w", newline="") as f:
            wr = csv.writer(f)
            wr.writerow(["frame", "dx", "dy", "rmse", "overlap", "match"])
            for fr, p, dx, dy, rmse, ov in rows:
                wr.writerow([fr, dx, dy, f"{rmse:.2f}", f"{ov:.3f}",
                             "yes" if rmse <= args.max_rmse else "NO"])

    if args.label:
        print(args.label)
    print("  chain mode: frame-to-frame, accumulated" if args.chain
          else f"  reference {os.path.basename(ref_path)}")
    print(f"  capture scale {scale}x; dx/dy in 256-px units; template frac {args.frac}")
    print(f"  {'frame':>7} {'dx':>6} {'dy':>6}  {'rmse':>7}  overlap  match")

    ok = []
    for fr, p, dx, dy, rmse, ov in rows:
        good = rmse <= args.max_rmse
        if good:
            ok.append((fr, dx, dy))
        print(f"  {fr:>7} {dx:>6} {dy:>6}  {rmse:>7.2f}  {ov:>6.0%}"
              f"  {'ok' if good else 'NO MATCH'}")

    print(f"\n  {len(ok)}/{len(rows)} frames matched.")
    if ok:
        xs = [d for _, d, _ in ok]
        ys = [d for _, _, d in ok]
        print(f"  offset walked:  x {min(xs)}..{max(xs)}  ({max(xs)-min(xs)} columns)"
              f"   y {min(ys)}..{max(ys)}  ({max(ys)-min(ys)} rows)")
        bad = [r[0] for r in rows if r[4] > args.max_rmse]
        if bad:
            print(f"  {len(bad)} NO-MATCH frame(s): {', '.join(str(b) for b in bad[:12])}"
                  f"{'...' if len(bad) > 12 else ''} -- look there for a scene change")
    return 0


if __name__ == "__main__":
    sys.exit(main())
