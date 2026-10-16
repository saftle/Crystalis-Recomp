# Mod packages

**Empty, and deliberately — not for want of trying.** Two display mods were built,
measured and removed; `docs/research.md` §4 has the record. The short version:
this cartridge's horizontal world is **256 columns** (`$2000` and `$2400` are the
same page), so a margin has nothing real to show, and the PPU always generates
exactly 256×240 so there is no overscan to reveal either.

The directory and the build's preload copy stay, so the first real package needs
no restructuring.

A package is a **declaration**, not code. A `.nesmod` archive may not carry
native code, so it names features whose implementation is statically linked into
`nes_game` and selected by a stable id. Two consequences:

- A package **cannot carry a different licence from the code it points at**. It is
  the same work, described differently — see [`NOTICE.md`](../NOTICE.md).
- The manifest parser is **line-based** (`key = value`, `[[section]]` tables,
  `#` comments) and **single-line values only**. See the engine's
  `docs/MOD_PACKAGES.md` for the full schema.

## What goes in a new one

```
mods/packages/<package-id>/<version>/manifest.toml
```

The **version is a directory**, not a field you edit in place.

Packages are **data only, by necessity**. A `.nesmod` archive may not carry native
code, so a package is a *declaration* of a feature whose implementation is
statically linked into `nes_game` (in `src/crys_host_extras.c`) and selected by a
stable id. Two consequences worth knowing before writing the first one:

- A package **cannot carry a different licence from the code it points at**. It is
  the same work, described differently — see [`NOTICE.md`](../NOTICE.md).
- The manifest parser is **line-based** (`key = value`, `[[section]]` tables,
  `#` comments) and **single-line values only**. See the engine's
  `docs/MOD_PACKAGES.md` for the full schema.

## Rules learned the hard way on the sibling project

- **Features are independently enabled; the manifest format has no feature
  dependency.** So a feature that only makes sense alongside another one must be
  an `[[option]]` of that other feature, not a second feature. A toggle that can
  be enabled on its own and then quietly do nothing is worse than no toggle.
- **Every feature defaults to `default_enabled = false`.** A player who wants
  hardware parity must be able to leave it off without hunting for the setting.
- **A package declares an image identity**: `[[target]] rom_crc32` is the
  lowercase CRC-32 of the cartridge payload *after* the 16-byte iNES header —
  `bbe393db` for this ROM — alongside `game_id = "crystalis"` from
  `CMakeLists.txt`'s `NESRECOMP_GAME_ID`.
- **Hook sites are not plugins.** The `[[mod_function_hook]]` sites that a mod
  needs are declared in `src/game.toml` and bind by **address**; the manifest's
  `[[plugin]]` names the activation plugin only.
- **`copy_directory` only ADDS.** A package deleted from `mods/` still lingers in
  an existing build tree until you remove `build-cycle/mods/packages/<id>/` by
  hand.

`mods/state.toml` is **runtime** state written beside the executable, not a
source file. It is shared mutable state: **never run two `nes_game` processes
against one mods directory**, and be aware that a hand-written `[feature.values]`
table binds to the `[[feature]]` immediately above it — put it in the wrong place
and the option is silently dropped with no warning.