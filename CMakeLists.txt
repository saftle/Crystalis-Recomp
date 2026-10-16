# Crystalis — cycle backend game project.
#
# Mirrors external/nesrecomp/runner/cyc/project/CMakeLists.txt, which cannot be
# used directly once we add game-specific code: it declares only C (the recomp-ui
# launcher and the mod runtime are C++) and has no way to pass HOST_EXTRAS /
# MODS / GAME_ID. The submodule must stay pristine, so the game project lives
# here and wraps it.
#
# Cycle-accurate mode is the engine's default and only play path: the
# recompiler translates each ROM instruction into C with every CPU cycle's bus
# activity spelled out, and it runs against a cycle model of the console
# (6502, PPU, APU, DMAs, MMC3). Nothing is interpreted in the hot path.
#
# Differences from the shared project/CMakeLists.txt, as they become needed:
#   - HOST_EXTRAS src/crys_host_extras.c   game-specific hooks and mods
#   - MODS GAME_ID crystalis               the launcher's Mods screen
#   - a post-build copy of mods/ beside the executable (preloaded packages)
# None of them exist yet: the stock ROM runs on accurate timing with zero
# game-specific work, and that is the state worth measuring first.
cmake_minimum_required(VERSION 3.20)
project(CrystalisRecomp C CXX)

set(NESRECOMP_ROM "" CACHE FILEPATH "Existing game ROM (required)")
set(NESRECOMP_GAME_CONFIG "" CACHE FILEPATH "Existing game.toml (optional)")
set(NESRECOMP_CYCLE_SEEDS "" CACHE FILEPATH "Cycle seed file override (optional)")
set(NESRECOMP_CYCLE_CAPTURES "" CACHE FILEPATH "Cycle RAM capture file override (optional)")
set(NESRECOMP_HOST_COMPILER "" CACHE FILEPATH "Prebuilt host NESRecomp (optional)")
set(NESRECOMP_FDS_BIOS "" CACHE FILEPATH "FDS BIOS (optional; default game.toml [fds] bios)")
set(NESRECOMP_BOXART "" CACHE FILEPATH "Launcher box art, 24-bit .tga (optional)")
# Mod manifests target this id plus the image identity (CRC-32 of the cartridge
# payload after the iNES header): "bbe393db" for roms/Crystalis (USA, Europe).nes.
set(NESRECOMP_GAME_ID "crystalis" CACHE STRING "Id mod manifests target")
option(NESRECOMP_HEADLESS "Build without SDL window/audio support" OFF)

include("${CMAKE_CURRENT_LIST_DIR}/external/nesrecomp/runner/cyc/project.cmake")

set(options "")
if(NESRECOMP_HEADLESS)
    list(APPEND options HEADLESS)
endif()
if(NESRECOMP_BOXART)
    list(APPEND options BOXART "${NESRECOMP_BOXART}")
endif()

nesrecomp_add_cycle_game(nes_game
    ROM "${NESRECOMP_ROM}"
    GAME_CONFIG "${NESRECOMP_GAME_CONFIG}"
    SEED_FILE "${NESRECOMP_CYCLE_SEEDS}"
    CAPTURE_FILE "${NESRECOMP_CYCLE_CAPTURES}"
    RECOMPILER "${NESRECOMP_HOST_COMPILER}"
    BIOS "${NESRECOMP_FDS_BIOS}"
    ${options})