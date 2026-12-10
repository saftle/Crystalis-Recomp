# MesenCE Lua API — Quick Reference

For writing oracle probes (`tools/frame_gen/*.lua`, `tools/tas/mesen_tas.lua`).
The full API research and headless harness setup live in
[`research.md`](research.md) §16 and §23-equivalent oracle notes; the
test-runner recipe is in [`verification.md`](verification.md). (Same shape
as the sister project's reference; MesenCE 2.2.1.)

The MesenCE 2.2.1 API differs completely from older versions. **Never use
`emu.frame()`, `video.exportFrame()`, or `input.set()`** — they do not
exist. (`os.getenv` works and is used for script parametrization.)
**`emu.resume()` and `emu.reset()` crash with exit 255** in `--testRunner`
mode. When launched with `--testRunner rom.lua`, MesenCE runs frames
automatically; the Lua script only registers callbacks.

## Memory

- `emu.read(addr, memType, debug)` / `emu.write(addr, value, memType)`
- `emu.read16` / `emu.write16` / `emu.read32` / `emu.write32`
- `emu.convertAddress(addr, memType)` — live CHR/PRG bank mapping
- `emu.getMemorySize(memType)`

**Prefer the `*Debug` memory types** (`nesDebug`, `nesPpuDebug`). Plain
reads have side effects: reading `$2002` clears the status latch, reading
`$4016` advances the shift register. Note the sister project's finding:
`nesPpuDebug` is in the enum but its registration can fail, while `ppu`/
`ppuDebug` (not in the enum, i.e. nil) work only by fallback — pin names
against a `lua_probe.lua` dump before trusting a probe.

## CPU

- `emu.getCpuState(cpuType)` / `emu.setCpuState(state, cpuType)`
- `emu.getCpuCycleCount()` / `emu.getMasterClock()`

## Events/Callbacks

- `emu.addEventCallback(func, eventType)` / `emu.removeEventCallback(ref, eventType)`
- `emu.addMemoryCallback(func, callbackType, addr1, addr2, cpuType, memType)` — memory watch/breakpoint; the who-wrote-this-address probe
- **CDL tables are 0-indexed in a 1-indexed language.**

## Video

- `emu.getScreenSize()` / `emu.getScreenBuffer()` / `emu.getPixel(x, y)`
- `emu.takeScreenshot(path)`

Note: `getScreenBuffer()` and `getScreenSize()` ignore the overscan
setting (research §4.2) — `emu.takeScreenshot()` is the only Lua route to
the crop, and `getDrawSurfaceSize()` reports the geometry.

## Input

- `emu.setInput(buttons, port, subport)` — **only safe in `emu.eventType.inputPolled`**
- `emu.getInput(port, subport)`

## State

- `emu.getState()` / `emu.setState(state)` / `emu.createSavestate(path)` / `emu.loadSavestate(path)`
- `emu.reset()` — **crashes in `--testrunner` mode (exit 255)**
- `emu.resume()` — **crashes in `--testrunner` mode (exit 255)**
- `emu.stop(reason)` / `emu.breakExecution()` / `emu.step(stepType)`
- `createSavestate` only works inside `exec` callbacks

## Debug

- `emu.getCdlData(memType)` / `emu.getAccessCounters()` / `emu.resetAccessCounters()` / `emu.getRomInfo()`

## Event Types

`emu.eventType.inputPolled` (the only safe point for `setInput`) ·
`startFrame` · `endFrame` · `Nmi` · `Irq` · `Reset` · `StateLoaded` ·
`StateSaved` · `CodeBreak` · `HaltStarted` · `HaltEnded`

## Memory Types (NES)

`nesInternalRam` (`$0000-$07FF`) · `nesPrgRom` · `nesChrRom` ·
`nesNametableRam` (`$2000-$2FFF`) · `nesPaletteRam` · `nesSpriteRam`
(OAM, `$0000-$00FF`) · `nesSecondarySpriteRam`

## CPU Types

`emu.cpuType.nes`

## Settings for Headless

`EnableTestMode: true` · `Debug.ScriptWindow.AllowIoOsAccess: true` ·
`Debug.ScriptWindow.ScriptTimeout: 60` · `Nes.RamPowerOnState: 1`
(AllZeros) · `Nes.RandomizeMapperPowerOnState: false` ·
`Nes.RandomizeCpuPpuAlignment: false` · remove `mesen.lock`.
**`settings.json` sits beside the binary, not in `$HOME`** — see
[`known-issues.md`](known-issues.md).

## Logs

**`--testRunner` stdout carries no logs.** Everything a script produces
must be written to a file via `io.open`, or captured by
`emu.takeScreenshot`.
