#!/usr/bin/env python3
"""Host-decode agreement over a whole run (docs/research.md section 23).

For every settled frame, decode the current location from ROM (no guest
execution), place the machine's NT page by the shown-scroll formula

    world tile of NT cell (r, c) =
        (stx + ((c - stx%32) % 32),  sty + ((r - sty%30) % 30))

(stx/sty = shown scroll $02-$05 in tiles) and compare pattern tiles and
attribute bits cell by cell over the picture window. Cells whose world
tile falls outside the location rectangle (padding-screen territory the
clamps overshoot into) are counted separately, never scored.

    ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --load-state <town state> --frames <total> --input <cover vector> \\
        --ram-init zeros --frame-log-at mesen --frame-log tmp/x/flog.bin
    venv/bin/python3 tools/ws_decode_sweep.py \\
        "roms/Crystalis (USA, Europe).nes" tmp/x/flog.bin

Settled = dims loaded and >=40 frames since the location last changed
(the entry redraw sweep). Sampled every 4th frame.
"""
import sys, collections
sys.path.insert(0, "tools/tas")
import numpy as np
import cycframe

rom = open(sys.argv[1], "rb").read()[16:]
def u16(o): return rom[o] | rom[o + 1] << 8
def rec_file(cpu): return 0x14000 + (cpu - 0x8000)

worlds = {}
def world(loc):
    if loc in worlds: return worlds[loc]
    rec = rec_file(u16(0x14300 + 2 * loc))
    lay = rec_file(u16(rec)); gfx = rec_file(u16(rec + 2))
    W, H = rom[lay + 1] + 1, rom[lay + 2] + 1
    ext = rom[lay + 4]
    ids = [rom[lay + 5 + r * W + c] for r in range(H) for c in range(W)]
    g = rom[gfx:gfx + 7]
    ts = (g[3] & 0x3C) >> 2
    mt = np.zeros((15 * H, 16 * W), dtype=np.uint8)
    for r in range(H):
        for c in range(W):
            sid = ids[r * W + c]
            base = sid * 0x100 if sid < 0x100 else 0x14000 + (sid - 0x100) * 0x100
            mt[r * 15:(r + 1) * 15, c * 16:(c + 1) * 16] = \
                np.frombuffer(rom[base:base + 240], dtype=np.uint8).reshape(15, 16)
    tab = np.frombuffer(rom[0x10000 + ts * 0x400:0x10000 + (ts + 1) * 0x400],
                        dtype=np.uint8).reshape(4, 256)
    grid = np.zeros((mt.shape[0] * 2, mt.shape[1] * 2), dtype=np.uint8)
    for k, (dx, dy) in enumerate([(0, 0), (1, 0), (0, 1), (1, 1)]):
        grid[dy::2, dx::2] = tab[k][mt]
    atab = np.frombuffer(rom[0x13000 + ts * 0x40:0x13000 + (ts + 1) * 0x40],
                         dtype=np.uint8)
    attr_of_mid = np.array([((int(atab[m >> 2]) >> (2 * (m & 3))) & 3) for m in range(256)],
                           dtype=np.uint8)
    w = dict(W=W, H=H, ext=ext, ts=ts, mt=mt, grid=grid,
             attr=attr_of_mid[mt].repeat(2, axis=0).repeat(2, axis=1))
    worlds[loc] = w
    return w

def s16(v): return v - 65536 if v >= 32768 else v

stats = {}
def slot(loc):
    return stats.setdefault(loc, dict(frames=0, tiles=[0, 0], attrs=[0, 0],
                                      low=[0, 0], pad=0, stx=[10**9, -10**9],
                                      sty=[10**9, -10**9], bad=collections.Counter(),
                                      mrow=collections.Counter(), mcol=collections.Counter(),
                                      vtiles=[0, 0], vbad=collections.Counter(),
                                      worst=[]))

last_loc, since = None, 0
for rec in cycframe.records(sys.argv[2], want=("frame", "ram", "ciram", "cart")):
    loc = rec.ram[0x6C]
    if loc != last_loc: last_loc, since = loc, 0
    since += 1
    if since < 40 or rec.frame % 4: continue
    dims = tuple(rec.cart[0x2FC:0x300])[:2]
    if dims == (0, 0): continue
    ram = rec.ram
    w = world(loc)
    if w["ext"] & 0x80: continue                      # shops: separate system
    s = slot(loc); s["frames"] += 1
    stx = s16(ram[0x07D8] | ram[0x07D9] << 8) >> 3
    sty = ((ram[0x07DB] * 240 + ram[0x07DA]) >> 3)
    s["stx"][0], s["stx"][1] = min(s["stx"][0], stx), max(s["stx"][1], stx)
    s["sty"][0], s["sty"][1] = min(s["sty"][0], sty), max(s["sty"][1], sty)
    nt = np.frombuffer(rec.ciram[:960], dtype=np.uint8).reshape(30, 32)
    ntattr = np.frombuffer(rec.ciram[0x3C0:0x400], dtype=np.uint8).reshape(8, 8)
    GW, GH = w["grid"].shape[1], w["grid"].shape[0]
    fn_ok = fn_tot = 0
    for r in range(30):
        wy = sty + ((r - (sty % 30)) % 30)
        for c in range(32):
            wx = stx + ((c - (stx % 32)) % 32)
            if not (0 <= wx < GW and 0 <= wy < GH):
                s["pad"] += 1; continue
            mid = int(w["mt"][wy // 2, wx // 2])
            ok = int(nt[r, c]) == int(w["grid"][wy, wx])
            want = (int(ntattr[r >> 2, c >> 2]) >> (((r & 2) << 1) | (c & 2))) & 3
            oka = int(want == int(w["attr"][wy, wx]))
            s["tiles"][0] += ok; s["tiles"][1] += 1
            s["attrs"][0] += oka; s["attrs"][1] += 1
            if sty <= wy < sty + 24:
                s["vtiles"][0] += ok; s["vtiles"][1] += 1
                fn_ok += ok; fn_tot += 1
                if not ok: s["vbad"][(mid, (wx & 1, wy & 1), int(nt[r, c]),
                                      int(w["grid"][wy, wx]))] += 1
            if mid < 0x20:
                s["low"][0] += ok; s["low"][1] += 1
            if not ok and s["bad"].total() < 100000:
                s["bad"][(mid, (wx & 1, wy & 1), int(nt[r, c]),
                         int(w["grid"][wy, wx]))] += 1
                s["mrow"][(wy // 2) % 15] += 1
                s["mcol"][(wx // 2) % 16] += 1
    if fn_tot:
        s["worst"].append((fn_tot - fn_ok, rec.frame, stx, sty))
        s["worst"].sort(reverse=True); del s["worst"][5:]

for loc, s in sorted(stats.items()):
    t, a, lo = s["tiles"], s["attrs"], s["low"]
    print(f"loc ${loc:02X} frames={s['frames']} tiles {t[0]}/{t[1]} "
          f"({100*t[0]/max(t[1],1):.3f}%) attrs {a[0]}/{a[1]} "
          f"({100*a[0]/max(a[1],1):.3f}%) metatile<$20 tiles {lo[0]}/{lo[1]} "
          f"padding cells excluded={s['pad']}")
    print(f"  shown tile origin covered: x {s['stx']}  y {s['sty']}")
    vt = s["vtiles"]
    print(f"  playfield-window cells (24 tile rows): {vt[0]}/{vt[1]} ({100*vt[0]/max(vt[1],1):.3f}%)")
    if s["vbad"]:
        print("  top window mismatch (metatile, corner, NT, decoded):",
              [(hex(m), k, hex(t), hex(d), n)
               for (m, k, t, d), n in s["vbad"].most_common(8)])
    if s["worst"]:
        print("  worst frames:", sorted(s["worst"], reverse=True)[:5])
    if s["bad"]:
        print("  top mismatch (metatile, corner(dx,dy), NT tile, decoded tile):",
              [(hex(m), k, hex(t), hex(d), n)
               for (m, k, t, d), n in s["bad"].most_common(8)])
        print("  mismatches by metatile row-in-screen:", sorted(s["mrow"].items()))
        print("  mismatches by metatile col-in-screen:", sorted(s["mcol"].items()))
