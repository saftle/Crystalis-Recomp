#!/usr/bin/env python3
"""Does a screen come back with different graphics? And how long is a screen cut?

    venv/bin/python3 tools/screen_identity.py tas/runs/play2/cyc/frames.bin

Two questions about the neighbouring-screen preview (docs/research.md section 21.19),
both of which can kill the design cheaply, which is why they are asked first:

  1. If the identity of a screen is a fingerprint of its own picture, does the
     machine ever re-enter one screen with DIFFERENT graphics? A door opening, a
     bridge collapsing, a day/night flag. If yes, the neighbour you cached on the
     first visit is stale on the second, and identity-by-fingerprint is unsafe.

  2. How many frames does a cut take? The game draws a whole 32x30 block at once,
     so CIRAM flips in one frame, but the PICTURE takes whatever is in the frame
     line buffer. Snapshot a cut mid-flight and you cache a torn screen.

CIRAM IS THE SIGNAL, NOT THE PICTURE, and that is deliberate:

  * 2 KB per frame against 120 KB for the picture -- 14,434 frames is 29 MB of
    CIRAM instead of 1.8 GB, so this runs in seconds.
  * It ignores sprites, which move. The player walking across a screen changes the
    picture every frame and changes CIRAM never, which is exactly what you want
    from an identity function.
  * It is the game's own screen state, not the PPU's rendering of it.

    venv/bin/python3 tools/screen_identity.py pic.png

dumps picture statistics instead, for question 2's cut timing.

TWO THINGS THIS IS NOT, and both have bitten this project:

  * **It is not a seam gate.** It validates nothing about rendering. The preview
    design reconstructs nothing, so there is nothing to gate.
  * **A cut and a detail change are told apart by HOW MUCH changed**, not by
    whether the hash changed. A hash change alone cannot distinguish "walked into
    the next screen" from "opened a door", and assuming it can is how you end up
    teaching a map a false adjacency.
"""

import argparse
import hashlib
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tas"))
import cycframe  # noqa: E402

#: 1.0 -- of the bytes that differ between two distinct CIRAM snapshots, above
#: this and it is a new screen rather than the same screen with something opened.
#:
#: CHOSEN, NOT FITTED. A door is a handful of tiles in a 1024-byte nametable, so
#: well under 1%. A new screen replaces essentially everything -- but not quite: the
#: status bar band is drawn from the same tiles on every screen, so 100% is not
#: reachable either. The distribution this tool prints IS the justification; if
#: there is no gap around this number, the two cases are not separable this way and
#: the tool says so rather than picking a winner.
CUT_THRESHOLD = 0.10

NAMETABLE = 1024  # one physical page; this cart mirrors horizontally (§1, §4.6)


def frame_stats(path):
    """[(frame, ciram_bytes)] streamed, so a long run stays cheap."""
    for r in cycframe.records(path, want=("frame", "ciram")):
        yield r.frame, r.ciram[:NAMETABLE]


def segments(frames):
    """[(start, end, ciram, n_frames)] over maximal runs of identical CIRAM."""
    out = []
    cur = None
    for f, c in frames:
        if cur is not None and cur[2] == c:
            cur[1] = f
            continue
        if cur is not None:
            out.append(tuple(cur))
        cur = [f, f, c]
    if cur is not None:
        out.append(tuple(cur))
    return out


def diff_frac(a, b):
    """Fraction of the nametable that differs. Cheap: bytes are 0..255."""
    n = sum(1 for x, y in zip(a, b) if x != y)
    return n / float(len(a))


def picture_hash(r):
    """One hash per frame's picture, plus the raw indices.

    numpy because a 14,434-frame run is 14,434 x 61,440 byte comparisons and a
    Python loop over that is minutes per pass.
    """
    import numpy as np
    pix = cycframe.picture_indices(r.picture)
    a = np.frombuffer(bytes(pix), dtype=np.uint8)
    return hashlib.blake2b(a.tobytes(), digest_size=8).digest(), a


def picture_segments(path, lo, hi):
    """[(start, end, hash, arr, n_frames)] over runs of an identical picture.

    This is the function that decides the design: if the picture is as churning as
    CIRAM, a fingerprint cannot identify a screen and §5's identity step is dead.
    """
    import numpy as np
    out, cur = [], None
    for r in cycframe.records(path, want=("frame", "picture")):
        if not (lo <= r.frame <= hi):
            continue
        h, a = picture_hash(r)
        if cur is not None and cur[3] == h:
            cur[1] = r.frame
            continue
        if cur is not None:
            out.append(tuple(cur))
        cur = [r.frame, r.frame, h, h, a]
    if cur is not None:
        out.append(tuple(cur))
    return out, np


def picture_stats(path, lo, hi):
    """How many picture pixels change per frame across [lo, hi]."""
    segs, np = picture_segments(path, lo, hi)
    rows = []
    for i in range(1, len(segs)):
        a, b = segs[i - 1][4], segs[i][4]
        d = int(np.count_nonzero(a != b))
        rows.append((segs[i][0], d, d * 100.0 / a.size))
    return rows, segs


def best_translation(prev, cur, radius, np):
    """(best_shift_dx, best_shift_dy, best_fraction_differing).

    IS THE NEW FRAME THE OLD ONE MOVED? That is the whole cut test, and it needs
    nothing but the two pictures.

    A camera pan is a pure translation of the nametable, so frame N is frame N-1
    shifted by the camera delta and no shift has to exceed the animation noise
    (measured: < 1% of pixels, water and torches). A screen cut replaces the
    content, so **no shift in the search box explains it** and the best residual
    stays large.

    BOTH AXES ARE SEARCHED. Crystalis pans in both (research §18.6), and a
    vertical-only pan fails a horizontal-only test — which would make every
    vertical pan look like a cut.

    WHY NOT JUST USE A MAGNITUDE THRESHOLD? Because it was tried and it is wrong.
    A town dump shows cuts at **29.6%** and pans sustained at **18-36%**: the bands
    overlap, so no single number separates them. The magnitude test's only job here
    is to SKIP the expensive search on frames that are already calm.

    A cut is also ISOLATED and a pan is SUSTAINED, which is a second discriminator
    and costs nothing -- but it is not sufficient alone, because a pan pauses when
    the player stops (frames 3391-3394 go 32.30%, 0.03%, 0.01%, 32.40%). Hence the
    translation test rather than the shape test.
    """
    H, W = cur.shape
    best = 100.0
    bdx = bdy = 0
    for dy in range(-radius, radius + 1):
        for dx in range(-radius, radius + 1):
            a = prev[max(0, dy):H + min(0, dy), max(0, dx):W + min(0, dx)]
            b = cur[max(0, -dy):H + min(0, -dy), max(0, -dx):W + min(0, -dx)]
            if a.size == 0 or a.shape != b.shape:
                continue
            f = float(np.count_nonzero(a != b)) * 100.0 / b.size
            if f < best:
                best, bdx, bdy = f, dx, dy
    return bdx, bdy, best


def find_cuts(path, lo, hi, magic=8.0, residual=8.0, radius=4, np=None):
    """[(frame, dx, dy, residual_pct)] -- frames no translation explains.

    `magic` is the coarse skip: a frame already within `magic` percent of the last
    one is animation or a slow pan and cannot be a cut, so the 81-shift search is
    skipped. `residual` is the cut test: even after the best shift this much still
    differs.

    Prints the confusion against the frames a town dump says are known, because a
    detector nobody checked against a known positive is not a measurement.
    """
    import numpy as np
    prev = None
    prevf = None
    cuts = []
    for r in cycframe.records(path, want=("frame", "picture")):
        if not (lo <= r.frame <= hi):
            continue
        a = np.frombuffer(bytes(cycframe.picture_indices(r.picture)), dtype=np.uint8)
        a = a.reshape(cycframe.PICTURE_H, cycframe.PICTURE_W)
        if prev is not None:
            d0 = float(np.count_nonzero(prev != a)) * 100.0 / a.size
            if d0 >= magic:
                dx, dy, res = best_translation(prev, a, radius, np)
                if res >= residual:
                    cuts.append((r.frame, dx, dy, res, d0))
        prev = a
        prevf = r.frame
    return cuts


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("frame_log")
    ap.add_argument("--cut-threshold", type=float, default=CUT_THRESHOLD)
    ap.add_argument("--pic", action="store_true",
                    help="segment on the picture instead of CIRAM")
    ap.add_argument("--lo", type=int, default=0)
    ap.add_argument("--hi", type=int, default=10**9)
    ap.add_argument("--cuts", action="store_true",
                    help="find screen cuts: frames no translation of the previous "
                         "frame explains")
    ap.add_argument("--magic", type=float, default=8.0,
                    help="coarse skip threshold, %% (default 8)")
    ap.add_argument("--residual", type=float, default=15.0,
                    help="cut if the best shift still leaves this %% differing "
                         "(default 15; measured empty band 14-16)")
    ap.add_argument("--radius", type=int, default=4,
                    help="search +- this many pixels in each axis (default 4)")
    args = ap.parse_args()

    if args.cuts:
        cuts = find_cuts(args.frame_log, args.lo, args.hi, args.magic,
                         args.residual, args.radius)
        print(f"  {len(cuts)} cuts in frames {args.lo}..{args.hi} "
              f"(magic {args.magic}%, residual {args.residual}%, "
              f"radius +-{args.radius})")
        if cuts:
            print("\n  residual distribution -- THE JUSTIFICATION FOR THE THRESHOLD:")
            res = sorted(c[3] for c in cuts)
            for lo, hi in ((0, 2), (2, 5), (5, 8), (8, 10), (10, 12), (12, 14),
                           (14, 16), (16, 18), (18, 22), (22, 30), (30, 101)):
                n = sum(1 for v in res if lo <= v < hi)
                if n:
                    print(f"    {lo:>3}% .. {hi:>3}%   {'#' * min(46, n)} {n}")
            below = [v for v in res if v < args.residual]
            above = [v for v in res if v >= args.residual]
            if below and above:
                print(f"    widest gap: {max(below):.2f}% .. {min(above):.2f}%  "
                      f"({min(above)-max(below):.2f}% wide)")
        print(f"\n  {'frame':>7} {'best dx':>8} {'best dy':>8} {'residual':>9} {'raw':>8}")
        for f, dx, dy, res_, d0 in cuts:
            print(f"  {f:>7} {dx:>8} {dy:>8} {res_:>8.2f}% {d0:>7.2f}%")
        known_cut = {2463, 2575, 2578, 2581, 2584, 2603, 2606, 2609,
                     3020, 3423, 3426, 3429}
        known_pan = set(range(2648, 2657)) | set(range(2678, 2718)) \
            | set(range(2745, 2794)) | set(range(3286, 3392)) \
            | set(range(3135, 3175)) | set(range(3224, 3250))
        got = {c[0] for c in cuts}
        inwin = lambda S: {x for x in S if args.lo <= x <= args.hi}
        kc, kp = inwin(known_cut), inwin(known_pan)
        if kc or kp:
            print(f"\n  scored against the town dump ({len(kc)} known cuts, "
                  f"{len(kp)} known pan frames):")
            print(f"    known cuts found     {len(kc & got)}/{len(kc)}"
                  f"   missed: {sorted(kc - got)}")
            fp = kp & got
            print(f"    known pans fired on  {len(fp)}/{len(kp)}"
                  f"   {'CLEAN' if not fp else 'at ' + str(sorted(fp))}")
        return 0

    if args.pic:
        rows, segs = picture_stats(args.frame_log, args.lo, args.hi)
        if not rows:
            print(f"  no picture changes in frames {args.lo}..{args.hi}")
            return 0
        print(f"  {len(segs)} distinct pictures over {len(rows)+1} frames")
        print(f"  {'frame':>7} {'px changed':>11}  {'% of screen':>11}")
        for f, d, pct in rows:
            bar = "#" * min(50, int(pct))
            print(f"  {f:>7} {d:>11}  {pct:>10.2f}%  {bar}")
        vals = sorted(p for _, _, p in rows)
        lens = sorted(s[1] - s[0] + 1 for s in segs)
        print(f"\n  per-change picture delta: median {vals[len(vals)//2]:.3f}%  "
              f"p90 {vals[int(len(vals)*0.9)]:.3f}%  max {vals[-1]:.2f}%")
        print(f"  picture lifetime: median {lens[len(lens)//2]} frames, "
              f"min {lens[0]}, max {lens[-1]}")
        print("\n  READ THIS BEFORE BELIEVING IT: a screen with water, torches or a")
        print("  scrolling status bar changes a few hundred pixels every frame and")
        print("  is still one screen. The question is not 'does it change' but")
        print("  'does it change by a bounded amount' -- compare the median against")
        print("  the max, not against zero.")
        return 0

    segs = segments(frame_stats(args.frame_log))
    print(f"  {len(segs)} distinct CIRAM snapshots in {args.frame_log}")

    # Every boundary: how much changed. This distribution is the whole answer to
    # "can a cut and a detail change be told apart at all".
    bounds = []
    for i in range(1, len(segs)):
        f = diff_frac(segs[i - 1][2], segs[i][2])
        bounds.append((f, segs[i - 1][1], segs[i][0], segs[i][1] - segs[i][0] + 1))
    if not bounds:
        print("  only one snapshot in the whole run; nothing to compare")
        return 0

    vals = sorted(b[0] for b in bounds)
    cuts = [b for b in bounds if b[0] >= args.cut_threshold]
    dets = [b for b in bounds if b[0] < args.cut_threshold]
    print(f"  {len(cuts)} boundaries at or above {args.cut_threshold:.0%} "
          f"changed nametable (screen change)")
    print(f"  {len(dets)} below it (same screen, something opened)")
    print()
    print("  changed-fraction distribution:")
    for lo, hi in ((0, .001), (.001, .01), (.01, .10), (.10, .30), (.30, .50),
                   (.50, .80), (.80, 1.01)):
        n = sum(1 for v in vals if lo <= v < hi)
        if n:
            print(f"    {lo:>5.0%} .. {hi:>5.0%}   {'#' * min(50, n)} {n}")

    gap = None
    below = [v for v in vals if v < args.cut_threshold]
    above = [v for v in vals if v >= args.cut_threshold]
    if below and above:
        gap = (max(below), min(above))
        print(f"\n  widest empty band: {gap[0]:.4%} .. {gap[1]:.4%}  "
              f"({gap[1]-gap[0]:.4%} wide)")
    else:
        print("\n  ** No clean separation. Every boundary is on one side of the "
              "threshold, so a cut and a detail change are NOT separable by size "
              "alone and this tool cannot answer question 1. **")

    print(f"\n  detail changes (same screen, re-entered with different graphics):")
    if not dets:
        print("    none -- one snapshot per screen visit; fingerprinting is SAFE")
    else:
        print(f"    {'at frame':>9} {'prev ended':>10}  changed")
        for f, pe, s, n in sorted(dets, key=lambda b: -b[0])[:20]:
            print(f"    {s:>9} {pe:>10}  {f:>7.2%}")

    lens = sorted(b[3] for b in cuts)
    if lens:
        print(f"\n  screen lifetime at a change: median {lens[len(lens)//2]} frames, "
              f"min {lens[0]}, max {lens[-1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())