#!/usr/bin/env bash
set -euo pipefail

# Quick build + run on the cycle-accurate backend — the only play path.
#
# A bare run opens a window. Scripts pass the host's headless-implying flags
# (--frames / --input / --screenshot / --frame-log ...) instead.
set -e

cd "$(dirname "$0")"

ROM="roms/Crystalis (USA, Europe).nes"

# recomp-ui is the pre-boot launcher plus the in-game menu. project.cmake's
# auto-detect only looks in ${CMAKE_SOURCE_DIR}/recomp-ui, which is not where our
# checkout lives, so passing the real path explicitly is load-bearing rather than
# belt-and-braces. OFF builds the window without launcher or menu.
RECOMP_UI="${NESRECOMP_RECOMP_UI:-$PWD/external/recomp-ui}"

echo "=== Building (cycle backend) ==="
# The vendored SDL2 that ships with the engine is Windows-only (it ships
# lib/x64/SDL2.lib, no .so), so a windowed Linux build must be pointed at the
# system SDL2. Without this the link picks the Windows import lib and fails.
#
# This is the project's own CMakeLists.txt, not the submodule's
# runner/cyc/project one: it declares CXX and can carry HOST_EXTRAS / MODS /
# GAME_ID, which the shared project file cannot express. The submodule stays
# pristine.
cmake -S . -B build-cycle \
  -DNESRECOMP_ROM="$PWD/$ROM" \
  -DNESRECOMP_GAME_CONFIG="$PWD/src/game.toml" \
  -DNESRECOMP_HEADLESS=OFF \
  -DNESRECOMP_RECOMP_UI="$RECOMP_UI" \
  -DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2
cmake --build build-cycle -j$(nproc)

echo "=== Running (cycle backend) ==="
./build-cycle/nes_game "$ROM" "$@"