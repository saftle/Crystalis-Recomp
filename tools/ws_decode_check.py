#!/usr/bin/env python3
"""Offline check of the host-side map decoder (docs/research.md section 23).

Decodes a location straight from the ROM file -- MapData pointer table at
$14300, Layout graphics, metatile screens, tileset corner/attribute tables --
with NO guest execution, and compares the resulting pattern-tile grid against
the machine's own nametable page from a --frame-log record. The nametable is a
circular 32x30 window, so the comparison searches every wrap offset; the best
offset IS the placement, and its score is the verdict.

    ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
        --frames 3400 --input tas/vectors/crys_town_right.input --ram-init zeros \\
        --frame-log-at mesen --frame-log tmp/x/flog.bin
    venv/bin/python3 tools/ws_decode_check.py \\
        "roms/Crystalis (USA, Europe).nes" tmp/x/flog.bin [location]

Tileset and corner order are searched (all 12 tilesets); the winning tileset
is then checked against the Graphics byte formula ($67 & $3C) >> 2. Mismatches
are reported by metatile id, so flag-alternative tiles (< $20, section 23.2)
show up as a named class rather than noise.
"""
import sys, collections
sys.path.insert(0, "tools/tas")
import numpy as np
import cycframe

rom = open(sys.argv[1], "rb").read()[16:]          # PRG payload
WANT_LOC = int(sys.argv[3], 0) if len(sys.argv) > 3 else None

def u16(off): return rom[off] | (rom[off + 1] << 8)
def rec_file(cpu): return 0x14000 + (cpu - 0x8000)  # bank-5 slot $8000

# a settled record in the requested location (default: Leaf), well past the
# 30-frame full-screen redraw that follows a location change. WS_FRAME=<n>
# picks an exact record instead (animation A/B: same place, later frame).
import os
want_frame = os.environ.get("WS_FRAME")
target = None; first_seen = None
for rec in cycframe.records(sys.argv[2], want=("frame", "ram", "ciram", "cart")):
    if want_frame is not None:
        if rec.frame == int(want_frame): target = rec; break
        continue
    loc = rec.ram[0x6C]
    if WANT_LOC is not None and loc != WANT_LOC: continue
    if WANT_LOC is None and loc != 2: continue
    if tuple(rec.cart[0x2FC:0x300])[:2] == (0, 0): continue   # transition frames
    if first_seen is None: first_seen = rec.frame
    if rec.frame < first_seen + 100: continue
    target = rec; break
assert target, "no frame in the requested location"
loc = target.ram[0x6C]
def words(off): return [u16(off + 2 * i) for i in range(5)]
lay_cpu, gfx_cpu = words(rec_file(u16(0x14300 + 2 * loc)))[:2]
lay, gfx = rec_file(lay_cpu), rec_file(gfx_cpu)
music, wm1, hm1, anim, ext = rom[lay:lay + 5]
W, H = wm1 + 1, hm1 + 1
ids = [rom[lay + 5 + r * W + c] for r in range(H) for c in range(W)]
g = list(rom[gfx:gfx + 7])
tileset_formula = (g[3] & 0x3C) >> 2
print(f"frame {target.frame} loc ${loc:02X}  {W}x{H} screens  ids={[hex(i) for i in ids]}")
print(f"graphics bytes {g}  tileset formula (${g[3]:02X}&$3C)>>2 = {tileset_formula}  "
      f"chr banks ${g[5]:02X}/${g[6]:02X}")

# metatile grid (rows = 15*H, cols = 16*W)
mt = np.zeros((15 * H, 16 * W), dtype=np.uint8)
for r in range(H):
    for c in range(W):
        sid = ids[r * W + c]
        base = sid * 0x100 if sid < 0x100 else 0x14000 + (sid - 0x100) * 0x100
        mt[r * 15:(r + 1) * 15, c * 16:(c + 1) * 16] = \
            np.frombuffer(rom[base:base + 240], dtype=np.uint8).reshape(15, 16)
print(f"metatiles < $20 (flag-alternative class): {(mt < 0x20).sum()} of {mt.size}")
nt = np.frombuffer(target.ciram[:1024], dtype=np.uint8).reshape(32, 32)[:30].copy()

import itertools
CORNERS = [(0, 0), (1, 0), (0, 1), (1, 1)]   # TL, TR, BL, BR as (dx, dy)
def build(ts, corners=CORNERS):
    raw = np.frombuffer(rom[0x10000 + ts * 0x400:0x10000 + (ts + 1) * 0x400],
                        dtype=np.uint8)
    if os.environ.get("WS_LAYOUT") == "interleaved":
        tab = raw.reshape(256, 4).T.copy()          # [corner][id], metatile-major storage
    else:
        tab = raw.reshape(4, 256)                    # [corner][id], corner-major storage
    grid = np.zeros((mt.shape[0] * 2, mt.shape[1] * 2), dtype=np.uint8)
    for k, (dx, dy) in enumerate(corners):
        grid[dy::2, dx::2] = tab[k][mt]
    return grid

def search(grid):
    b = (-1, 0, 0)
    for by in range(grid.shape[0]):
        rr = np.roll(grid, -by, axis=0)[:30]
        for bx in range(grid.shape[1]):
            s = int((np.roll(rr, -bx, axis=1)[:, :32] == nt).sum())
            if s > b[0]: b = (s, bx, by)
    return b

best = None
for ts in range(12):
    s, bx, by = search(build(ts))
    if best is None or s > best[0]: best = (s, ts, bx, by)
score, ts, bx, by = best
print(f"best: tileset {ts} (formula {tileset_formula}: {'MATCH' if ts == tileset_formula else 'DIFFER'}), "
      f"NT origin at world tile ({bx},{by}), {score}/960 tiles equal ({100*score/960:.2f}%)")

# corner-order permutations at the winning tileset: is TL,TR,BL,BR really right?
perm_best = []
for perm in itertools.permutations(range(4)):
    corners = [CORNERS[i] for i in perm]
    s, pbx, pby = search(build(ts, corners))
    perm_best.append((s, perm, pbx, pby))
perm_best.sort(reverse=True)
print("corner permutations, top 3 (score, table-row->position perm, bx, by):")
for s, perm, pbx, pby in perm_best[:3]:
    print(f"  {s}/960 perm={perm} at ({pbx},{pby})")
s, perm, bx, by = perm_best[0]
corners = [CORNERS[i] for i in perm]
grid = build(ts, corners)
tab = np.frombuffer(rom[0x10000 + ts * 0x400:0x10000 + (ts + 1) * 0x400],
                    dtype=np.uint8).reshape(4, 256)
pred = np.roll(np.roll(grid, -by, axis=0), -bx, axis=1)[:30, :32]
bad = collections.Counter()
wt = np.roll(np.roll(mt, 0, axis=1), 0, axis=0)
rows_bad = np.argwhere(pred != nt)
for r, c in rows_bad:
    wx, wy = (bx + c) % grid.shape[1], (by + r) % grid.shape[0]
    bad[int(mt[wy // 2, wx // 2])] += 1
print(f"mismatched tiles: {len(rows_bad)}; by metatile id (top 8): "
      f"{[(hex(k), v) for k, v in bad.most_common(8)]}")
# are the machine's tiles at mismatched spots among the metatile's own four
# corner patterns (animation swaps within the metatile) or foreign ids?
memb = collections.Counter()
for r, c in rows_bad:
    wx, wy = (bx + c) % grid.shape[1], (by + r) % grid.shape[0]
    mid = int(mt[wy // 2, wx // 2])
    memb["own-corner" if int(nt[r, c]) in set(int(tab[k][mid]) for k in range(4))
          else "foreign"] += 1
print("mismatched NT tiles:", dict(memb))
pairs = collections.Counter()
for r, c in rows_bad:
    wx, wy = (bx + c) % grid.shape[1], (by + r) % grid.shape[0]
    pairs[(int(mt[wy // 2, wx // 2]), int(nt[r, c]))] += 1
print("mismatch (metatile -> NT tile) pairs, top 12:",
      [(hex(m), hex(t), n) for (m, t), n in pairs.most_common(12)])
hi = sum(1 for mid in mt.flat if mid >= 0x80)
print(f"metatiles >= $80 in world: {hi} of {mt.size}")
if len(rows_bad):
    wxs = [(bx + int(c)) % grid.shape[1] for _, c in rows_bad]
    wys = [(by + int(r)) % grid.shape[0] for r, _ in rows_bad]
    print("mismatch world tile X%32 buckets:",
          collections.Counter(x % 32 for x in wxs).most_common(6))
    print("mismatch world tile Y%30 buckets:",
          collections.Counter(y % 30 for y in wys).most_common(6))
    print("first 20 mismatch world tiles (x,y):", list(zip(wxs, wys))[:20])
ram = target.ram
print(f"camera $3C-$3F = ({ram[0x3C]|ram[0x3D]<<8:04X},{ram[0x3E]:02X},{ram[0x3F]:02X})  "
      f"shown $02-$05 = ({ram[0x02]:02X},{ram[0x03]:02X},{ram[0x04]:02X},{ram[0x05]:02X})  "
      f"$3A=${ram[0x3A]:02X} $3B=${ram[0x3B]:02X}")
print(f"shown tile origin = ({(ram[0x02]|ram[0x03]<<8)>>3}, {ram[0x04]>>3}+{ram[0x05]}*30)")
sty = (ram[0x04] >> 3) + ram[0x05] * 30
vis = [r for r in range(30) if sty <= (by + r) % grid.shape[0] <= sty + 29]
eq = (pred == nt)
print(f"picture-visible rows {vis}: {int(eq[vis].sum())}/{len(vis)*32} equal "
      f"({100*eq[vis].sum()/(len(vis)*32):.2f}%)")
badvis = collections.Counter()
for r, c in np.argwhere(~eq):
    if r not in vis: continue
    wx, wy = (bx + int(c)) % grid.shape[1], (by + int(r)) % grid.shape[0]
    badvis[(int(mt[wy // 2, wx // 2]), int(nt[r, c]))] += 1
print("visible-row mismatch pairs:", [(hex(m), hex(t), n) for (m, t), n in badvis.most_common(12)])
# attributes: predicted palette bits per metatile vs the machine's $23C0 table
atab = np.frombuffer(rom[0x13000 + ts * 0x40:0x13000 + (ts + 1) * 0x40], dtype=np.uint8)
def attr2(mid): return int((int(atab[mid >> 2]) >> (2 * (mid & 3))) & 3)
ntattr = np.frombuffer(target.ciram[0x3C0:0x400], dtype=np.uint8).reshape(8, 8)
na = nb = 0; lowvis = 0
for r in vis:
    for c in range(32):
        wx, wy = (bx + c) % grid.shape[1], (by + r) % grid.shape[0]
        mid = int(mt[wy // 2, wx // 2])
        if mid < 0x20: lowvis += 1
        want = (int(ntattr[r >> 2, c >> 2]) >> (((r & 2) << 1) | (c & 2))) & 3
        na += 1; nb += (want == attr2(mid))
print(f"attributes: {nb}/{na} equal ({100*nb/na:.2f}%)   visible metatiles < $20: {lowvis} tiles")
