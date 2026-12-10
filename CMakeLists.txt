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
# Differences from the shared project/CMakeLists.txt:
#   - project(... C CXX)                      the launcher and mod runtime are C++
#   - HOST_EXTRAS src/crys_host_extras.c      the playthrough recorder + diagnostics
#   - MODS GAME_ID crystalis                  the launcher's Mods screen
#   - a post-build copy of mods/ beside the executable (preloaded packages)
# The engine's own project file cannot express HOST_EXTRAS, MODS or GAME_ID and
# declares only C, so the game project lives here and the submodule stays
# pristine.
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
    MODS
    GAME_ID "${NESRECOMP_GAME_ID}"
    HOST_EXTRAS "${CMAKE_CURRENT_LIST_DIR}/src/crys_host_extras.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_ws.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_recon.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_display.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_crt_filter.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_epx.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_mmpx.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_xbr.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_cheats.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_demo.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_demo_ui.cpp"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_flicker.c"
                "${CMAKE_CURRENT_LIST_DIR}/src/crys_diorama.c"
    ${options})

# The picture filters are hot: the CRT filter runs over nine output pixels
# for every picture pixel, the scalers over four to sixteen, on every
# presented frame. Compiling those four files at -O3 is worth about a
# third of their running time over the default and does not reorder
# floating-point work, so the pictures are byte-identical either way
# (the sister project's measurement; its research section 38).
if(NOT MSVC)
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/src/crys_crt_filter.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/crys_epx.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/crys_mmpx.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/crys_xbr.c"
        PROPERTIES COMPILE_OPTIONS "-O3")
endif()

# The diorama view (src/crys_diorama.c) rides the engine's presentation-only
# voxel renderer: the cycle adapter (cyc_presentation.c) plus the two
# shared sources, compiled with NESRECOMP_CYCLE_PRESENTATION so they read
# the cycle machine instead of the legacy function-level runner. The
# voxel adapter reads camera keybinds through keybinds.c.
target_sources(nes_game PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/cyc/cyc_presentation.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/src/voxel_renderer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/src/voxel_screen_profile.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/src/keybinds.c")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/src/voxel_renderer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/src/voxel_screen_profile.c"
    PROPERTIES COMPILE_DEFINITIONS "NESRECOMP_CYCLE_PRESENTATION")
target_include_directories(nes_game PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/external/nesrecomp/runner/include")

# The mod catalog lives beside the executable. Six packages ship
# (crystalis.overscan-crop and crystalis.widescreen, mutually exclusive;
# crystalis.crt, crystalis.upscaler, crystalis.remove-sprite-limit and
# crystalis.diorama, which compose with either), all off by default, so
# the copy preloads them on a fresh build with nothing else to do.
#
# Note that copy_directory only ADDS: a package deleted from mods/ still lingers
# in an existing build tree until you remove build-cycle/mods/packages/<id>/ by
# hand, and a state.toml naming a package this build does not have hard-fails
# the catalog at boot rather than degrading to stock.
add_custom_command(TARGET nes_game POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_LIST_DIR}/mods" "$<TARGET_FILE_DIR:nes_game>/mods"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_LIST_DIR}/cheats" "$<TARGET_FILE_DIR:nes_game>/cheats"
    COMMENT "Preloading mod packages and cheats beside nes_game")