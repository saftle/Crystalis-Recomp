# `docs/` — developer documentation index

The README is player-facing; everything for working on the port is here. One
fact lives in exactly one file, and every other file holds a pointer, not a
copy. (This split follows the sister project, Super Dodge Ball Recomp.)

## Current state — read first

| File | For | Stability |
|---|---|---|
| [`AGENTS.md`](../AGENTS.md) | operating manual for coding agents — rules, commands, gotchas | settled |
| [`plan.md`](plan.md) | open items, in-progress work, current position | changes weekly |
| [`verification.md`](verification.md) | the gate manual — co-simulation, per-feature checklists | settled |
| [`known-issues.md`](known-issues.md) | environment pitfalls, verified engine facts, capture traps | settled |
| [`mesen-lua-api.md`](mesen-lua-api.md) | MesenCE Lua API quick reference for oracle probes | settled |
| [`widescreen.md`](widescreen.md) | the widescreen feature: shipped decode (§23), gate, margin sprites, traps | settled |
| [`tools/README.md`](../tools/README.md) | index of every measurement tool, one line each | settled |

## The deep record — cite, don't edit lightly

| File | For |
|---|---|
| [`research.md`](research.md) | every measurement behind a claim, §1–§19 plus §20–§23 stubs; co-simulation, battery saves, sprites, MMC3 IRQ, save-state anchors, the town walks that settled the world-extent question |

Everything in `research.md` and `widescreen.md` §§20–22 is historical
measurement: it records *what was true when measured*, including failures
and superseded designs. Do not rewrite it to match the current tree — add a
new section or fix it in `plan.md` instead, and let the record say what it
said. The shipped widescreen design is `widescreen.md` §23 and its
one-page condensation at the top of that file.

## Historical — do not treat as current

- Completed plan items live in `research.md` (measurement rationale) keyed
  to their original plan item number; anything still in `plan.md`'s Open
  Items is live work.
- The strip-and-count widescreen design (§20), the neighbour-screen design
  (§21), and the guest-call expansion route (§22) are superseded by the
  §23 ROM decode. Their measurements remain the evidence; their mechanisms
  do not ship.
- Archived engine patch 002 (`patches/archived/`) is dormant because the
  widescreen feature asks for a fixed width once; see
  [`patches/archived/archived-patches.md`](../patches/archived/archived-patches.md).

## How the docs split

- **`AGENTS.md`** (~200 lines): rules, commands, hard constraints, pointers.
  Loaded every session — the only file to read on entry.
- **`plan.md`**: what is open, what was decided, item numbers as stable IDs.
- **`verification.md` / `known-issues.md`**: how to check a change, and what
  trips people up.
- **`research.md` / `widescreen.md`**: the measurement record — §-referenced
  everywhere, never renumbered.
- **`tools/` + `tools/README.md`**: each harness with its own README where
  it needs one (`state/`).

## Attribution

Everything third-party this port builds on carries its own license and
provenance: [`NOTICE.md`](../NOTICE.md) and
[`patches/active-patches.md`](../patches/active-patches.md). This project
itself is PolyForm Noncommercial 1.0.0 — [`LICENSE.md`](../LICENSE.md).
