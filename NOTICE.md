# Crystalis Recomp

## Attribution

**Crystalis recompilation and integration work**

- Copyright 2026 Saftle
- Licensed under the PolyForm Noncommercial License 1.0.0, see
  [LICENSE.md](LICENSE.md)

Game-specific C lives in `src/crys_host_extras.c` (crop, recorder, trace,
widescreen activation, audio default), `src/crys_ws.c` (the widescreen
decode/compositor), `src/crys_recon.c` (a diagnostic rebuild), and
`src/crys_display.c` with `src/crys_crt_filter.c`, `src/crys_epx.c`,
`src/crys_mmpx.c`, `src/crys_xbr.c` (the picture filters; the last four
carry the third-party notices below), `src/crys_cheats.c` (the cheat
engine), `src/crys_demo.c` / `src/crys_demo_ui.cpp` (demo capture/replay),
`src/crys_flicker.c` (sprite-limit removal), alongside `CMakeLists.txt`,
`src/game.toml` and the surrounding scripts — the licence above covers those.
A `.nesmod` manifest package cannot be licensed separately from the code it
declares, because it is a pointer, not an implementation.

**NESRecomp**, which this project is built on

- Copyright 2026 Matthew Stanley and contributors
- <https://github.com/mstan/nesrecomp>
- Licensed under the PolyForm Noncommercial License 1.0.0

`external/nesrecomp` is a separate repository included as a pinned submodule and
carries its own license and third-party attribution. Its working tree carries
exactly four active patches, `001-frame-state-capture` (77 insertions),
`002-game-default-audio-synthesis` (12 insertions),
`003-controller-clock-during-extra-scanlines` (49 insertions) and
`004-menu-item-capacity` (1 line changed), all strictly
additive and upstreamable as-is; see `patches/active-patches.md`.

**recomp-ui**, the launcher and in-game menu for the windowed build

- Copyright 2026 Matthew Stanley and contributors
- <https://github.com/RetroPortingToolKit/recomp-ui>
- Licensed under the MIT License

Pinned as a submodule at `external/recomp-ui/`, whose own LICENSE and third-party
attribution (Dear ImGui, stb_\*, tinyfiledialogs — each retaining its own license)
travel with that checkout. Built from source into `nes_game`. There is no prebuilt
recomp-ui binary and none is redistributed here.

**CRT/composite filter** (`src/crys_crt_filter.c`, vendored) — the filter
from NJH-1001's fork of nesrecomp (`runner/src/crt_filter.c` at `a546dfe`,
where the RCRness CRT presentation lives), modified in one place (the
replication scale is a parameter). That fork is PolyForm Noncommercial
1.0.0, the same licence as this project.

**MMPX scaler** (`src/crys_mmpx.c`) — Morgan McGuire and Mara Gagiu's
"MMPX Style-Preserving Pixel Art Magnification" (JCGT 10(2), 2021),
transcribed from the authors' MIT-licensed C reference; the MIT notice
travels in the source file.

**xBR scalers** (`src/crys_xbr.c`) — Hyllian's xBR level-2/level-3 shaders
from `libretro/glsl-shaders`, ported to CPU C. MIT-licensed; the notice
travels in the source file. (xBRZ implementations are GPL and are not used;
EPX in `crys_epx.c` is implemented here from the published Scale3x rule
table for the same reason.)

**libretro-database**, the cheat-code collection
<https://github.com/libretro/libretro-database>. Its
`Crystalis (USA).cht` supplied the 132 entries in
`cheats/Crystalis (USA, Europe).cht` (fetched 2026-12-10 at commit
`c6bfd13`), all shipped disabled. **The upstream project's licence is
CC BY-SA 4.0** — its only licence file, and not GPL — recorded here as a
fact about *that project*. It is not a claim over our file: a cheat code
is a short functional instruction ("hold this address at this value")
with no expressive content of its own, and the file is ours in part.
Nothing else from that repository is used or re-hosted, and no file of
theirs is imported into `src/`. Its own project notes the cheat files
are auto-generated and untested, which is why the entries are labelled
unverified (see `cheats/README.md`) rather than presented as working
codes — our cartridge dump also differs from the retail dump they were
written against (research §12).

**Cheat formats, decoders, and why no GPL source is in the tree.** The
obvious references are GPL — RetroArch (`cheat_manager.c`, GPL-3.0) and
libretro-fceumm (`src/cheat.c`, GPL-2.0) — and this project is PolyForm
Noncommercial, so a transcribed GPL routine would be a problem for the
whole repository rather than for one file. `src/crys_cheats.c` therefore
implements published *specifications*, not those implementations: the
Game Genie decoder implements the Code Masters / Galoob device's code
encoding per the published technical notes (quoted in the source), the
Pro Action Replay / GameShark decoder implements that layout's own
convention of discarding the leading byte, and the `.cht` parser
implements the documented RetroArch file layout. A file format and a
code encoding are not copyrightable, and implementing a published
scheme is not derivative of whichever project also implements it. The
Game Genie decoder is verified against the notes' worked examples
(`GOSSIP` → `$D1DD`/`$14`) by comparing the Game Genie spelling against
the raw `AAAA:VV` spelling over a full run — identical `--hash-out`.

**MesenCE**, the verification oracle

- Copyright the MesenCE contributors — <https://github.com/nesdev-org/MesenCE>
- Fetched at setup time and gitignored, never committed. It carries its own
  license; see that repository.

**SDL2** is a system dependency resolved at configure time (`-DSDL2_DIR` pointing
at the system SDL2 CMake config) and is not shipped here. SDL2 itself is
zlib-licensed, Copyright Sam Lantinga and contributors.

## Game content and rights holders

This repository contains no Crystalis ROM and no assets extracted from one. The
recompilation configuration describes addresses, layout and hashes only. You must
supply your own legally obtained copy of the ROM.

Crystalis (日本刀剣伝説 *Nihon Tōken Densetsu: Ninja Ryūkenden*, "Crystalis")
was developed by **Compile** (Compile Heart, formerly MSX) and originally
published by **SNK** in 1989 for the Japanese MSX2 and Famicom. The North
American release was published by SNK of America. Rights to the series have
passed between entities since, including Compile Heart and SNK. The ROM this
project targets is the one included in **SNK's 40th Anniversary Collection**,
which is a re-release of that original and carries no modifications of its own.

*Mailer Bound*, *Ninja Ryūkenden* and the related Compile titles are covered by
the same rights.

**This project is not affiliated with, endorsed by, sponsored by, or approved by
Compile, Compile Heart, SNK, Nintendo, or any other company holding rights in
the game, nor by any of their parents, subsidiaries, affiliates, successors or
assignees.** It is an independent non-commercial fan project. Trade, brand and
product names are used only to identify the hardware and software recompiled here
and to credit the tools it builds on, and remain the property of their respective
owners. *Crystalis* is a trademark of its respective owner.

The license in this repository covers the source code here. It grants no rights
to the game itself.

A build of this project produces a statically recompiled — machine-translated —
build of the original 6502 code. That is inherent to static recompilation and is
the distribution model used by other recompilation projects. No prebuilt binary is
distributed here: the generated C, the built executable and the build directory are
gitignored, and the game's code and assets are not included in any form.

## AI disclosure

This project was developed with the assistance of AI coding agents, which were
used for the project scaffolding, the build and setup scripts, the
configuration, and substantial parts of the documentation. The human maintainer
directs the work, reviews the output, decides what ships, and is responsible for
the contents of this repository.

The upstream projects this builds on — NESRecomp, recomp-ui, MesenCE and the
RetroPortingToolKit documentation — are not covered by this statement. Each
carries its own authorship, its own licensing and its own account of how it was
built, published by its own authors; the attribution is recorded above.