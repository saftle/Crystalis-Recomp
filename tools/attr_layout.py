#!/usr/bin/env python3
"""Score candidate background-attribute layouts against the machine's own picture.

    venv/bin/python3 tools/attr_layout.py PROBE.bin BG.png [--top 12]

PROBE.bin is written by the host extras' CRYS_WS_PROBE, which runs *inside* the
CRYS_WS_DUMP block so the nametable, the per-line scroll table and the palette
RAM all come from the same frame as the capture. That is not tidiness: the scroll
table and the palette both move every frame, and a probe taken at a different frame
compares two different games and answers nothing.

Why this exists
---------------
The NES attribute table maps one byte to four 8x8-tile quadrants. Cartridges that
do not follow that exactly are common enough that the layout has to be measured
rather than assumed -- the sibling project found one byte per 4x4 tiles with the
quadrant at (tile >> 1) & 1, and got there by scoring whole pixels against the
machine's own background capture.

Two rules this script exists to enforce
---------------------------------------
1. **Compare RGB, never a recovered palette index.** Palette RAM slots share
   colours, so mapping a pixel back to "the slot the lut found first" silently
   relabels it and every candidate then scores as wrong. The earlier attempt at
   this search did exactly that and reported 0/435 on a band known to be correct.
2. **Validate against a known positive first.** Run it on a frame the resolver
   already reproduces (a boot frame, research 4.11) and confirm the winning rule
   scores well below the losers. A negative-result tool that has never seen a
   positive cannot distinguish "no rule works" from "the tool is broken" -- which
   is how a broken search came to look like a finding twice.
"""

import argparse
import sys

import numpy as np
from PIL import Image

NT, SCROLL, PALETTE, CHR = 2048, 720, 96, 8192
BIT = 7 - np.arange(8)                      # bit 7 is the leftmost pixel


def load(probe_path, bg_path):
    d = open(probe_path, "rb").read()
    if len(d) < NT + SCROLL + PALETTE + CHR:
        raise SystemExit(f"attr_layout: {probe_path} is {len(d)} bytes, too short "
                         f"for a probe (need at least {NT + SCROLL + PALETTE + CHR})")
    nt = np.frombuffer(d[:NT], dtype=np.uint8)                     # 2 x 1024
    sc = np.frombuffer(d[NT:NT + SCROLL], dtype=np.uint8).reshape(240, 3)
    pal = np.frombuffer(d[NT + SCROLL:NT + SCROLL + PALETTE],
                        dtype=np.uint8).reshape(32, 3).astype(np.int64)
    chr_ = np.frombuffer(d[NT + SCROLL + PALETTE:NT + SCROLL + PALETTE + CHR],
                         dtype=np.uint8).astype(np.int64)
    bg = np.asarray(Image.open(bg_path).convert("RGB")).astype(np.int64)
    if bg.shape != (240, 256, 3):
        raise SystemExit(f"attr_layout: {bg_path} is {bg.shape}, expected (240, 256, 3)")
    return nt, sc, pal, chr_, bg


def attribute_candidates(nt, sc, pal, chr_, bg, y_lo, y_hi, x_lo):
    """Yield (label, wrong, total) for every address/quadrant rule in the space.

    The attribute table's *address* is not a variable: on a 30-row nametable page
    it is rows 30-31, page offset 0x3C0, by construction. What a cartridge varies
    is how many tiles one byte covers (`step`) and how the byte's two bits are split
    into four quadrants. For a byte covering step x step tiles, the quadrant of a
    tile is which half of the byte it sits in, so the shift is
    (row_half * 4 + col_half * 2) row-major -- the textbook -- or the transpose.
    step == 1 means one byte per tile, i.e. no quadrants at all and the byte's low
    two bits ARE the palette.
    """
    sx = sc[:, 0].astype(np.int64)
    sy = sc[:, 1].astype(np.int64)
    bt = sc[:, 2].astype(np.int64)
    base_attr = np.arange(1024).reshape(32, 32)      # only for shapes, see below

    for step in (1, 2, 4, 8):
        half = max(step // 2, 1)
        for order in ("row", "col"):
            if step == 1:
                label = "one byte per tile, low 2 bits are the palette"
            else:
                label = (f"one byte per {step}x{step} tiles, quadrant "
                         f"{'row-major (textbook)' if order == 'row' else 'column-major'}")
            wrong = total = 0
            for y in range(y_lo, y_hi):
                wy = int(sy[y])
                page = 1 if wy >= 240 else 0
                ty = (wy - page * 240) >> 3
                chbase = 0x1000 if bt[y] else 0
                wx = (int(sx[y]) + np.arange(x_lo, 256)).astype(np.int64)
                col = (wx >> 3) % 32
                bit = 7 - (wx & 7)
                tile = nt[page * 1024 + ty * 32 + col].astype(np.int64)
                at = nt[page * 1024 + 0x3C0 + (ty // step) * 8 + (col // step) % 8].astype(np.int64)
                if step == 1:
                    q = (at & 3).astype(np.int64)
                else:
                    rh = (ty % step) // half
                    ch = (col % step) // half
                    shift = (rh * 4 + ch * 2) if order == "row" else (ch * 4 + rh * 2)
                    q = (at >> shift) & 3
                lo = chr_[(chbase + tile * 16 + (wy & 7)) & 0x1FFF]
                hi = chr_[(chbase + tile * 16 + 8 + (wy & 7)) & 0x1FFF]
                v = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1)
                idx = np.where(v != 0, q * 4 + v, 0)
                got = pal[idx]
                want = bg[y, x_lo:256]
                wrong += int((np.abs(got - want).sum(axis=1) > 12).sum())
                total += 256 - x_lo
            yield label, wrong, total


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("probe")
    ap.add_argument("bg")
    ap.add_argument("--rows", default="0:240", help="scanline band lo:hi (default all)")
    ap.add_argument("--from-x", type=int, default=8,
                    help="skip the leftmost N columns (PPUMASK bit 1 clips them)")
    ap.add_argument("--top", type=int, default=10)
    args = ap.parse_args()

    lo, hi = (int(v) for v in args.rows.split(":"))
    nt, sc, pal, chr_, bg = load(args.probe, args.bg)
    print(f"attr_layout: {args.probe} vs {args.bg}, rows {lo}..{hi - 1}, x >= {args.from_x}")
    res = sorted(attribute_candidates(nt, sc, pal, chr_, bg, lo, hi, args.from_x),
                 key=lambda r: (r[1] / r[2], r[0]))
    for label, wrong, total in res[:args.top]:
        print(f"  {wrong / total:7.2%} wrong   {label}")
    if len(res) > args.top:
        print(f"  ... {len(res) - args.top} worse; worst {res[-1][0] / res[-1][2]:.2%}")
    best = res[0]
    print(f"\n  best: {best[1] / best[2]:.2%} wrong")
    if best[1] / best[2] > 0.05:
        print("  NO CANDIDATE IS GOOD. Before concluding the layout is unusual, check")
        print("  the tool against a frame the resolver already reproduces:")
        print("    venv/bin/python3 tools/attr_layout.py bootprobe boot_bg.png")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())