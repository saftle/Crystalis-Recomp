# Mod packages

**Seven ship: `crystalis.overscan-crop`, `crystalis.widescreen`,
`crystalis.crt`, `crystalis.upscaler`, `crystalis.ppu-overclock`,
`crystalis.remove-sprite-limit` and `crystalis.diorama`.** The crop presents the game's own **248×222**
rectangle of the 256×240 picture instead of all of it — which is what an
emulator's overscan removal does, and what a video of this game in one shows. It
is off by default, and the rectangle is derived from the box the game draws
inside rather than from a generic setting: the status bar's blue field is
`x=12..251` inside a 4 px border, so the box's outer edge is `x=8..255` and its
bottom border ends at `y=225` — giving **left 8, right 0, bottom 14**, plus a top
of 4 for the repeating leftover band above the game's own art.

The crop is **asymmetric on purpose**. MesenCE's own setting takes the same off
every side because it has to work for every cartridge, and on this one its
8/8/8/8 removes a band that is 57.4% drawn art; the right margin does not exist
at all, because the game's box closes on the last column.

**Nothing can be *revealed***: the PPU always generates exactly 256×240, and
anything drawn outside it would be fabricated, so no package here may paint a ring
around the picture. A crop removes pixels; it never reveals any.

**A wider canvas is a different question, and on this cartridge the answer is yes**
(`docs/widescreen.md` §23). `$2000` and `$2400` are the same page, so the *nametable*
is 256 columns wide — but that is the window, not the map. A location is a grid of
256×240 screens; the game streams it through the 32-column nametable as the
absolute camera (`$3C–$3F`) pans, and the widescreen feature decodes the whole
location from ROM at that position, margins ahead of the camera included,
clipped to the location rectangle (solid black outside). The centre stays the
machine's own picture.

The geometry note still holds and the wide feature honours it: it is built on the
**248×222** rectangle above rather than on the raw 256×240, because
those eight left columns, four top rows and fourteen bottom rows would otherwise sit
at the outer edge of a wider frame — the exact artefact this crop removes.

The two picture filters are a different kind of thing: they do not present a
different rectangle, they re-present whatever picture the crop or the wide
canvas produced, as the last stage of the present chain. `crystalis.crt`
draws a JVC-style phosphor mask with composite bleed and halation, at 3×
alone and 1:1 over an upscaler's picture; `crystalis.upscaler` scales with
EPX (3×), MMPX (2×) or xBR level 2/3 (2×–4×). They compose with each other
and with both display modes — they are deliberately not in the
`display-mode` exclusive group — and because they change the picture's
size, the window scale must be 1 with either on (the filter *is* the
scale). Both off by default; headless: `--crt 1`, `--upscaler KIND`,
`--upscaler-scale N`.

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

## Enabling one without the launcher

The launcher writes `mods/state.toml` beside the executable. A headless run reads
the same file, but only when told where the catalog is:

```bash
cat > build-cycle/mods/state.toml <<'EOF'
format_version = 1

[[package]]
id = "crystalis.overscan-crop"
version = "1.0.0"

[[feature]]
package_id = "crystalis.overscan-crop"
id = "crop-overscan"
enabled = true
EOF

./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \
  --frames 900 --ram-init zeros --mods-root build-cycle/mods \
  --present-out "tmp/crop/p_%05d.png" --present-every 300
```

The feature prints `crys: overscan crop on, 248x222 (left 8 top 4 right 0
bottom 14)` when it activates. **`--mods-root` is not optional in a headless
run** — without it the catalog is never read and the feature silently stays off,
which looks exactly like a feature that does nothing.

`--crop game | L:T:R:B | off` overrides the saved selection (the host applies
options after the mods activate), which is how the feature gets exercised in a
scripted run without a mods directory, and how another emulator's crop numbers
can be checked against this one without a rebuild.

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