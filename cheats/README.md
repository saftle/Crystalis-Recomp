# cheats/

`Crystalis (USA, Europe).cht` is a **RetroArch / libretro cheat file**. It is
copied beside `nes_game` at build time and loaded at power-on (named after
the ROM this binary was built from), or explicitly with `--cheats <path>`.
Every entry ships **disabled**: the in-game menu (Escape → Cheats) lists one
row per entry, all off, and nothing is armed until you turn a row on or pass
`--cheat CODE` on the command line.

## What the format is, and where it came from

Nothing here is invented. The file layout (`cheats = N`, `cheatN_desc`,
`cheatN_code`, `cheatN_enable`) and the four code spellings are the ones
RetroArch and the NES libretro cores settle on between them. That is what
makes the format worth supporting: a `.cht` from **libretro-database**
loads here unchanged, and a `.cht` that works in a libretro NES core works
here.

| spelling | meaning | mechanism here |
|---|---|---|
| `AAAA:VV` | freeze `AAAA` to `VV` | `cyc_mod_poke`, every frame |
| `AAAA?CC:VV` | write `VV` while `AAAA` still reads `CC` | `cyc_mod_peek` + poke |
| `AAAA:VV` at `$8000+` | substitute `VV` for the byte read at `AAAA` | ROM read override |
| 8 hex digits | Pro Action Replay / GameShark; **leading byte discarded** | as above |
| 6 or 8 chars | Game Genie (`APZLGITYEOXUKSVN`); 8-char form carries a compare | ROM read override |

Several codes may share one line, joined by any of `+ , ; . _` or a space —
`--cheat 03C1:FF;03C0:FF` is one cheat string holding two codes.

Turning a freeze **off** puts back the byte the machine held when the
cheat first wrote it — merely stopping the writes would leave the frozen
value in RAM forever.

## What a Game Genie code cannot do here

A recompiled machine has already turned some bytes into C. An **opcode**
is a `goto`; an **address operand** is a compile-time constant
(`recompiler/src/cyc_codegen.c`). Those bytes are not on the bus any more,
so no read hook can reach them. Immediates and data operands *are* read at
run time and do respond — the engine's ROM read substitution hooks both
the bus read and the folded-constant read, which is why a substitution
changes the constants the game compares against and the data it reads out
of a ROM table, but cannot retarget an instruction. `src/crys_cheats.c`
has the long version; the engine half is upstream
(`cyc_mod_set_rom_read_override()`, PR #69) — see `runner/cyc/cyc_mod.h`
in the engine submodule.

## Provenance

The 132 entries came from
[libretro-database](https://github.com/libretro/libretro-database)'s
`cht/Nintendo - Nintendo Entertainment System/Crystalis (USA).cht`
(fetched 2026-12-10 at commit `c6bfd13`), shipped here under this
project's ROM name with every entry still disabled. They are
**unverified**: that project's own notes call the files auto-generated and
untested, and several entries here are duplicates/alternatives of each
other (the file carries the same effect at different values more than
once). They are here to be measured, not because they are known to work
on this cartridge dump — note the dump difference is real (research §12:
our CHR differs from the retail dump the codes were written against, so
ROM-substitution codes in particular may land differently). Codes that
target the 8 KB battery RAM at `$6000-$7FFF` (the inventory "Row"/"Slots"
entries) poke through the same path; the engine refuses addresses it
cannot write, and the cheat engine reports refusals rather than failing
silently.

**The upstream project's licence is CC BY-SA 4.0** — its only licence
file, and not GPL — recorded here as a fact about *that project*. No
licence claim is made over the codes themselves: a cheat code is a short
functional instruction — "hold this address at this value" — with no
expressive content of its own, and the file is ours in part (renamed for
this ROM; any codes written for this project go below the database
entries, marked as such). Nothing else from that repository is used. See
`NOTICE.md`.

**The code that reads this file is ours, and implements published
specifications rather than GPL source.** The Game Genie decoder follows
the Code Masters / Galoob device's code encoding as documented at
<https://tuxnes.sourceforge.net/gamegenie.html>; the Pro Action Replay /
GameShark decoder follows that layout's own convention; the `.cht`
parser follows the documented file layout. RetroArch (`GPL-3.0`) and
libretro-fceumm (`GPL-2.0`) implement the same formats, and transcribing
either would be a copyleft problem for the whole repository, so neither
was. The decoder is checked against the technical notes' own worked
examples (`GOSSIP` → `$D1DD`/`$14`, `ZEXPYGLA` → `$94A7`/`$02`/`$03`)
against the real binary: the Game Genie spelling and the raw `AAAA:VV`
spelling of the same substitution must produce identical runs.
