#!/usr/bin/env python3
"""Measurement 1 (docs/research.md section 23.7): the true camera.
Per frame, from a --frame-log-at mesen log:
  $3C-$3F persistent clamped camera, $02-$05 latched shown scroll,
  $3A/$3B post-clamp offset, $34-$37 working copy, $6C location,
  battery $62FC-$62FF dims.
Checks (Leaf, $6C==2): shown-clamped == $3A (X) / $3B (Y), at lags -1/0/+1;
clamp ranges; $3A/$3B value distributions.
"""
import sys, collections
sys.path.insert(0, "tools/tas")
import cycframe

def s8(b): return b - 256 if b >= 128 else b
def s16(v): return v - 65536 if v >= 32768 else v

rows = []
for rec in cycframe.records(sys.argv[1], want=("frame", "ram", "cart")):
    ram, cart = rec.ram, rec.cart
    if ram is None or cart is None or len(ram) < 0x100 or len(cart) < 0x300:
        continue
    u16 = lambda a: ram[a] | (ram[a+1] << 8)
    rows.append(dict(
        f=rec.frame,
        loc=ram[0x6C],
        shownX=u16(0x02), shownYlo=ram[0x04], shownYhi=ram[0x05],
        workX=u16(0x34), workYlo=ram[0x36], workYhi=ram[0x37],
        camX=u16(0x3C), camYlo=ram[0x3E], camYhi=ram[0x3F],
        dA=s8(ram[0x3A]), dB=s8(ram[0x3B]),
        d30=s8(ram[0x30]), d31=s8(ram[0x31]),
        dims=(cart[0x2FC], cart[0x2FD], cart[0x2FE], cart[0x2FF]),
    ))
print(f"records: {len(rows)}  frames {rows[0]['f']}..{rows[-1]['f']}")
print("locations:", collections.Counter(r["loc"] for r in rows).most_common(8))

leaf = [r for r in rows if r["loc"] == 2]
print(f"Leaf frames: {len(leaf)}  dims($62FC..FF) seen:", collections.Counter(r["dims"] for r in leaf).most_common(3))
if not leaf: sys.exit("no Leaf frames")

def camY(r): return r["camYhi"] * 240 + r["camYlo"]
def shownY(r): return r["shownYhi"] * 240 + r["shownYlo"]
def workY(r): return r["workYhi"] * 240 + r["workYlo"]

xs = [s16(r["camX"]) for r in leaf]; ys = [camY(r) for r in leaf]
print(f"camX range: {min(xs)}..{max(xs)}   camY range: {min(ys)}..{max(ys)}")
print("$3A values:", sorted(collections.Counter(r['dA'] for r in leaf).items()))
print("$3B values:", sorted(collections.Counter(r['dB'] for r in leaf).items()))
print("$30/$31 at snapshot:", collections.Counter((r['d30'], r['d31']) for r in leaf).most_common(5))
print("$34-$37 == $3C-$3F rate:", sum(1 for r in leaf if (r["workX"], r["workYlo"], r["workYhi"]) == (r["camX"], r["camYlo"], r["camYhi"])), "/", len(leaf))

idx = {r["f"]: i for i, r in enumerate(rows)}
for lag in (-1, 0, 1):
    nx = ny = ny1 = n = 0; badx = []
    for r in leaf:
        j = idx[r["f"]] + lag
        if j < 0 or j >= len(rows): continue
        q = rows[j]
        if q["loc"] != 2: continue
        n += 1
        dx = s16(q["shownX"] - q["camX"])
        if dx == r["dA"]: nx += 1
        elif len(badx) < 3: badx.append((r["f"], dx, r["dA"]))
        dy = shownY(q) - camY(q)
        if dy == r["dB"]: ny += 1
        if dy in (r["dB"], r["dB"] - 1): ny1 += 1
    print(f"lag {lag:+d}: frames={n} X identity {nx}/{n}  Y identity {ny}/{n}  Y-or-minus1 {ny1}/{n}  badX examples={badx}")

print("\nlag0 mismatches (frame, dx vs $3A, dy vs $3B, dims):")
for r in leaf:
    dx = s16(r["shownX"] - r["camX"]); dy = shownY(r) - camY(r)
    if dx != r["dA"] or dy != r["dB"]:
        print(f"  f{r['f']} dx={dx} $3A={r['dA']} dy={dy} $3B={r['dB']} dims={r['dims']} cam=({s16(r['camX'])},{camY(r)})")
