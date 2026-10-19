# tools/state/

Save-state anchors for `tools/play_record.sh`: a played capture records the
inputs, and these pin the *machine*.

## What this is for

`play_record.sh` writes a vector, so a played session can be replayed. A vector
carries the INPUTS to a run, not the run. Crystalis generates dungeons and
derives loot and enemy placement from an RNG in RAM, and AGENTS.md's standing
warning is that a headless replay of a recorded windowed vector may not reproduce
it — so by the time you reach the artifact you can be measuring something else.

A save state pins CPU, RAM, PPU, mapper, APU, the host's frame counter and the
mods' records at one frame. The game's RNG is ordinary guest RAM, so it is pinned
with everything else. Loading the state puts a headless replay **exactly** on the
played run's machine from that frame on.

## What is measured here, and what is not

**This matters more than usual in this repo.** AGENTS.md: *"Do not assume a
headless replay of a windowed capture reproduces it. Re-derive rather than citing
the sibling project's finding as fact about this ROM."* The sibling project at
`~/Documents/Super Dodgeball Recomp/` has numbers on every question people are
tempting to cite, on the same engine revision. Those were not inherited — what
follows was measured on **this** ROM, on 2026-10-17, and where it is thin it says
so.

### The engine half, headless

| | |
|---|---|
| `--save-state 59` records | header frame **60** — the flag saves *after* frame M ran |
| `--load-state` + continue | **byte-identical** to an uninterrupted run of the same total length |
| `--frames` after `--load-state` | the **total**, not the frames after the load |

```
--frames 60 --save-state 59:a.bin          -> frame 60
--load-state a.bin --frames 62 --save-state 61:b.bin
--frames 62 --save-state 61:c.bin
cmp b.bin c.bin                            -> identical
```

### The gate, through a real window

Three captures, all 2600 frames, all `CRYS_ANCHOR=2400 CRYS_ANCHOR_PROBE=9`,
widescreen on, run under `xvfb-run`, each replayed with the command
`play_record.sh` printed and then asked with `state_check.py`:

| | capture 1 | capture 2 | capture 3 |
|---|---|---|---|
| Asked for frame 2400 | **saved at 2403** (3 late) | **saved at 2405** (5 late) | **saved at 2405** (5 late) |
| Probe | 2412, 9 past the anchor | 2414, 9 past | 2414, 9 past |
| Guest chunks at +9 | **0 differing** | **0 differing** | **0 differing** |
| Mod records at +9 | 0 differing | 0 differing | 0 differing |
| APU at +9 | 13 bytes | 14 bytes | 14 bytes |
| Gate | MATCHES | MATCHES | MATCHES |

Capture 3 also carried `CRYS_EXTRA="--crop game"`, so it covers the
flag-reaches-the-replay path as well.

So the anchor does its job on this cart, and all three replays came back clean.
Note the **lag is not a constant** — 3 frames then 5, for the same request on the
same ROM — which is why the frame that goes into `anchor.json` is the one the
server reported and never the one that was asked for.

**Three captures at one gap, and neither the gap nor the anchor frame is a
horizon.** Every anchor landed on the title screen, which is not the game doing
anything interesting. In the sibling project the onset was content-dependent — a
scripted capture had drifted where a played session had not, at the same gap.
Still unknown here: how far an anchor holds before it does not, whether a
panning map or gameplay behaves differently, and whether the windowed/headless
divergence AGENTS.md records as open is what a drifting `DRIFTED` is made of.
**Do not write a frame count down.**

### The size, and why it is not a formality

A windowed state here is **449 508 bytes**; the same run replayed headlessly
**without** `--mods-root` is **326 548**. The difference is one chunk:

```
CPU 20  HW 2072  TIME 8  CART 133720  PPU 4656  PICI 122880  PICL 1440
PICB 61440  APU 132  TRAC 12  HOST 40  MOD 122952  END        <- 449508
                                       ...no MOD...            <- 326548
```

The on-disk difference is **122 960**, not 122 952 — the chunk body plus its
8-byte tag/length header.

`MOD ` is `cyc.background`, one of the engine's own, not ours. The cause is an
asymmetry between the two hosts that is invisible until it is not:

- the **window** reads `<exe dir>/mods` unconditionally, with no flag to point it
  anywhere else (`cyc_sdl.c`);
- the **headless** host reads nothing at all unless given `--mods-root`
  (`cyc_session.c`: `if (!root) return true;`).

So a capture runs with whatever `build-cycle/mods/state.toml` selects and a bare
replay runs with no mods, and `state_check.py` reports `DIFFERENT SIZE` on every
capture — a red that means "not configured alike" and reads as "broken anchor".
`play_record.sh` snapshots the catalog to `mods/` in the capture directory and
prints `--mods-root` on every replay command. That is not tidiness; it is the
difference between a gate that can go green and one that cannot.

Also worth knowing: `build-cycle/mods` is **shared mutable state**. A replay that
read it live would change meaning the moment anyone flipped a feature, so the
capture carries its own copy.

## `state_anchor.py`

Takes the states out of a **running window** over its TCP debug server.

The windowed host is `cyc_sdl.c` and has no `--save-state F:FILE` — that flag is
`cyc_host.c`, the headless host. What the window has is `save_state path=...`,
which writes to any path and **replies with the frame it saved at**. That reply
is the whole reason this works: a `ping` frame and a save are separated by a host
loop, so the frame you asked for is not the frame you got, and only one of them
is right.

Exit 0 anchor taken (and probe taken if one was asked for), 1 the port never
opened, 2 nothing was saved, 3 the anchor is fine but the probe frame was never
reached. 2 and 3 are distinct on purpose: a state that exists and was not
verified is not a state that does not work.

One client at a time — the host's server holds a single connection
(`cyc_tcp.c`: `s_client`), so this cannot share a port with a RAM tap.

## `state_check.py`

Compares the replay's state against the window's probe state.

```
venv/bin/python3 tools/state/state_check.py tmp/<name>
```

Exit 0 the machine matches, 1 it does not, **2 examined nothing**.

**It walks the chunks.** A state is a tag/length sequence (`cyc_state.c`), and
saying "N of 326 548 bytes differ" without saying *where* would make the first
version useless: a difference scattered across RAM, CIRAM and the PPU means a
different machine, while a handful of APU bytes are a scope question. RAM is
deliberately not read out of the `HW  ` chunk — it sits at the offset of `ram` in
`HwMachine`, so extracting it means depending on a C struct's layout, and a tool
that reported a RAM diff after the layout moved would be reporting a lie.

**The APU is reported and is not fatal**, and on this cart that is a *decision*
with three thin measurements behind it: 13, 14 and 14 bytes at +9 here, 15–24 in
the sibling project, with every guest and mod chunk identical in every capture.
It is the one chunk no measurement in this project reads. Treat the figure as a
number to watch — a change in it would be the first sign of anything audio-side —
not as a bound.

## Both traps, and they are the same one

**A label you cannot trust is worse than no label.** The first version of this
(taken in the sibling project) used `read_ram` for the probe and labelled it with
the `ping` that preceded it. `ping` then a 2048-byte `read_ram` is two round
trips inside a 16.6 ms frame, so the RAM belongs 2–3 frames past the label. The
comparison built on it reported 160–460 differing RAM bytes at *every* frame,
which reads as "the replay is a different machine" and is actually a mislabelled
sample. A save state is used for the probe instead: it cannot be mislabelled,
because it says what frame it is.

**Check the gate can go green before believing a red.** This is the lesson the
`MOD ` chunk taught: a replay missing `--mods-root` produces a permanently red
gate on a build that is entirely correct — and "entirely correct" is what it
looked like. A red is supposed to mean the drift, but the same red appears if the
frame offset is wrong, if the state was rejected, or if the two sides ran with
different mods. Those are told apart structurally — same recorded frame, same
file length, per-chunk breakdown — not by judgement. **And the way to know the
instrument works at all is to watch it go green once**, which the capture above
does.