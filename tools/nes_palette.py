#!/usr/bin/env python3
"""The engine's 9-bit PPU colour index -> ARGB, as a lookup table.

hw_palette.c computes hw_palette_argb[512] from the measured 2C02 voltage
levels: a square wave between two levels per colour, phase is hue, the emphasis
bits attenuate part of the cycle. It is a pure function of the index, so the
table can be derived rather than transcribed -- which is the point. The
background capture is a picture, and a picture cannot be inverted back into
"which of the 64 colours the PPU emitted" without the table; with it, every
pixel of the capture inverts to the exact 9-bit index the PPU put out.

Nothing here is ROM-derived and nothing is transcribed: it is the same
arithmetic as external/nesrecomp/runner/cyc/hw_palette.c, in the same order, in
doubles. `verify` checks the result against the engine's own table through a
host build; without that, treat the table as matching by construction and
re-derive rather than cite a number from it.

    venv/bin/python3 tools/nes_palette.py            # print entry 0..63
    venv/bin/python3 tools/nes_palette.py --inverse 138,158,0
"""
import math

LEVEL_LOW = (0.350, 0.518, 0.962, 1.550)
LEVEL_HIGH = (1.094, 1.506, 1.962, 1.962)
BLACK = 0.518
WHITE = 1.962
EMPHASIS_ATTENUATION = 0.746


def _to_byte(c: float) -> int:
    if c <= 0:
        return 0
    if c >= 1:
        return 255
    return int(c * 255.0 + 0.5)


def _in_color_phase(hue: int, phase: int) -> bool:
    return (hue + phase) % 12 < 6


def _rgb(index: int) -> tuple:
    hue = index & 0x0F
    level = (index >> 4) & 3
    emphasis = index >> 6
    if hue > 13:
        level = 1
    low = LEVEL_LOW[level]
    high = LEVEL_HIGH[level]
    if hue == 0:
        low = high
    if hue > 12:
        high = low

    y = u = v = 0.0
    for p in range(12):
        s = high if _in_color_phase(hue, p) else low
        if ((emphasis & 1) and _in_color_phase(0, p)) or \
           ((emphasis & 2) and _in_color_phase(4, p)) or \
           ((emphasis & 4) and _in_color_phase(8, p)):
            s *= EMPHASIS_ATTENUATION
        s = (s - BLACK) / (WHITE - BLACK)
        angle = math.pi * (p - 0.5) / 6.0
        y += s
        u += s * math.cos(angle)
        v -= s * math.sin(angle)
    y /= 12.0
    u *= 2.0 / 12.0
    v *= 2.0 / 12.0
    return (_to_byte(y + 1.140 * v), _to_byte(y - 0.395 * u - 0.581 * v), _to_byte(y + 2.032 * u))


def table() -> list:
    return [_rgb(i) for i in range(512)]


def inverse(rgb, tab=None) -> int:
    """The index whose colour is exactly rgb, or -1 if none is."""
    tab = tab if tab is not None else table()
    want = tuple(int(v) for v in rgb)
    try:
        return tab.index(want)
    except ValueError:
        return -1


if __name__ == "__main__":
    import sys
    t = table()
    if len(sys.argv) > 1 and sys.argv[1] == "--inverse":
        for arg in sys.argv[2:]:
            print("%-16s -> %d" % (arg, inverse(tuple(int(x) for x in arg.split(",")))))
    else:
        for i in range(64):
            print("$%02X  (%3d,%3d,%3d)" % (i, *t[i]))