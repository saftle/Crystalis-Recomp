#!/usr/bin/env bash
# One-time setup: build dependencies, engine submodule, engine patches, the
# launcher submodule, the MesenCE oracle, and the first cycle-backend build.
#
# The guiding rule is that this script prints exactly what is missing and stops,
# rather than failing later with a confusing error. Everything it installs it
# says so out loud.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV_DIR="${SCRIPT_DIR}/venv"
PYTHON_BIN="${VENV_DIR}/bin/python3"
MESENCE_DIR="${SCRIPT_DIR}/external/mesence"
MESEN_BIN="${MESENCE_DIR}/Mesen"
TEST_ROMS_DIR="${SCRIPT_DIR}/external/nes-test-roms"
NESRECOMP_DIR="${SCRIPT_DIR}/external/nesrecomp"
RECOMP_UI_DIR="${SCRIPT_DIR}/external/recomp-ui"
ROM="${SCRIPT_DIR}/roms/Crystalis (USA, Europe).nes"

echo "=== Crystalis Recomp Setup ==="
echo ""

# ---- Build dependencies ----
echo ""
echo "Checking build dependencies..."
DEPS_OK=1
if ! command -v g++ &>/dev/null; then echo "MISSING: g++ — required (the launcher and mod runtime are C++)"; DEPS_OK=0; fi
if ! command -v cmake &>/dev/null; then echo "MISSING: cmake >= 3.20"; DEPS_OK=0; fi
if ! command -v make &>/dev/null; then echo "MISSING: make — required to build MesenCE from source"; DEPS_OK=0; fi
if ! command -v sdl2-config &>/dev/null; then echo "MISSING: SDL2 dev — required for the windowed build. Install: sudo apt-get install libsdl2-dev"; DEPS_OK=0; fi
if ! command -v xvfb-run &>/dev/null; then echo "MISSING: xvfb — required for headless MesenCE. Install: sudo apt-get install xvfb"; DEPS_OK=0; fi
if ! command -v python3 &>/dev/null; then echo "MISSING: python3 >= 3.11 — required to run the recompiler"; DEPS_OK=0; fi
if ! command -v dotnet &>/dev/null; then echo "NOTE: .NET SDK not found — needed only to build MesenCE from source; the prebuilt binary is used otherwise."; fi
if [ "${DEPS_OK}" = "0" ]; then echo ""; echo "Install the missing dependencies and re-run setup.sh."; exit 1; fi

# ---- Virtual environment ----
# The interpreter for everything in tools/. NOT optional: the co-simulation gate
# (tools/tas/) needs Pillow and numpy, and system python3 carries older versions
# of both — so a script that passes under one can fail under the other. One
# interpreter, used everywhere, is the whole point.
#
# Never recreated once it exists (AGENTS.md), and never installed into system
# python3.
if [ ! -d "${VENV_DIR}" ]; then
    echo ""
    echo "Creating virtual environment at ${VENV_DIR}..."
    python3 -m venv "${VENV_DIR}"
fi

echo ""
echo "Installing Python dependencies into the venv..."
if "${PYTHON_BIN}" -m pip install --upgrade pip >/dev/null 2>&1 \
  && "${PYTHON_BIN}" -m pip install -e "${SCRIPT_DIR}" >/dev/null 2>&1; then
    echo "  Pillow + numpy installed. Use ${VENV_DIR}/bin/python3 for tools/."
else
    echo "WARNING: pip install failed — continuing."
    echo "         The game still builds and runs; the co-simulation harness"
    echo "         (tools/tas/) will not work without Pillow and numpy."
fi

# ---- NESRecomp submodule (pinned; never floated) ----
# Check out the revision this repo records, never origin/master. Floating the pin
# here silently upgraded the engine 26 commits once without anyone asking, and
# left the working tree disagreeing with the recorded commit. Bump it
# deliberately — and gate the bump on both engines' suites, see AGENTS.md.
if [ -d "${NESRECOMP_DIR}/.git" ]; then
    echo ""
    echo "Updating NESRecomp submodule to the recorded revision..."
    git -C "${SCRIPT_DIR}" submodule update --init --recursive -- external/nesrecomp 2>&1 | tail -1
else
    echo ""
    echo "Initializing NESRecomp submodule..."
    git -C "${SCRIPT_DIR}" submodule update --init --recursive -- external/nesrecomp 2>&1 | tail -1
fi
echo "nesrecomp: $(git -C "${NESRECOMP_DIR}" rev-parse --short HEAD 2>/dev/null || echo 'MISSING')"

# ---- Game-specific engine patches (re-applied after every submodule checkout) ----
# Active patches live in patches/*.patch and are applied in filename order;
# patches/archived/ holds dormant ones that setup.sh deliberately ignores. A
# patch that no longer applies is skipped rather than failing the setup.
# Bare -p1 diffs, applied with `git apply` and no mail headers: `git am` would
# rewrite the submodule's history, which this project never does.
if [ -d "${SCRIPT_DIR}/patches" ]; then
    shopt -s nullglob
    for p in "${SCRIPT_DIR}"/patches/*.patch; do
        echo ""
        echo "Applying game patches to NESRecomp submodule..."
        cd "${NESRECOMP_DIR}"
        if git apply --check "$p" 2>/dev/null; then
            git apply "$p" && echo "  applied: $(basename "$p")"
        else
            echo "  skipped (already applied or conflicts): $(basename "$p")"
        fi
        cd "${SCRIPT_DIR}"
    done
    shopt -u nullglob
fi

# ---- recomp-ui (launcher + in-game menu for the window) ----
# Pinned like nesrecomp: the launcher's C ABI grows append-only and its headers
# must match the sources compiled in, so never mix revisions.
if [ ! -f "${RECOMP_UI_DIR}/recomp_ui.cmake" ]; then
    echo ""
    echo "Initializing recomp-ui submodule..."
    git -C "${SCRIPT_DIR}" submodule update --init -- external/recomp-ui 2>&1
fi
echo "recomp-ui: $(git -C "${RECOMP_UI_DIR}" rev-parse --short HEAD 2>/dev/null || echo 'MISSING — the build continues without the launcher')"

# ---- ROM ----
if [ ! -f "${ROM}" ]; then
    echo ""
    echo "No ROM at ${ROM}"
    echo "Drop your own legally obtained copy there, then re-run setup.sh."
    echo "Expected: CRC-32 BBE393DB (payload after the 16-byte header)"
    echo "          SHA-1  b96979921e09a1037a3de17d86f88a119d1a495a"
    exit 1
fi

# ---- MesenCE (the oracle) ----
# Not a submodule here: the repository is large and the binary is fetched, never
# committed. See external/ in .gitignore.
mkdir -p "${MESENCE_DIR}"

if [ -f "${MESEN_BIN}" ]; then
    echo ""
    echo "Mesen binary already exists at ${MESEN_BIN} — skipping build."
elif [ -d "${MESENCE_DIR}/.git" ]; then
    echo ""
    echo "Updating MesenCE source..."
    git -C "${MESENCE_DIR}" fetch origin 2>&1
    git -C "${MESENCE_DIR}" checkout master 2>&1
    echo "Building MesenCE..."
    ( cd "${MESENCE_DIR}" && USE_GCC=true make clean 2>&1 || true
      cd "${MESENCE_DIR}" && USE_GCC=true make -j"$(nproc)" 2>&1 ) \
      || echo "WARNING: MesenCE build failed."
else
    echo ""
    echo "Cloning MesenCE source..."
    git clone --depth 1 https://github.com/nesdev-org/MesenCE "${MESENCE_DIR}" 2>&1
    echo "Building MesenCE..."
    ( cd "${MESENCE_DIR}" && USE_GCC=true make -j"$(nproc)" 2>&1 ) \
      || echo "WARNING: MesenCE build failed."
fi

if [ -f "${MESEN_BIN}" ]; then
    echo "Mesen binary ready: ${MESEN_BIN}"
else
    echo "No Mesen binary at ${MESEN_BIN}."
    echo "The game builds and runs without it — MesenCE is only the verification"
    echo "oracle. To skip building from source, fetch the prebuilt release:"
    echo "  wget -O /tmp/mesen.zip https://github.com/nesdev-org/MesenCE/releases/download/2.2.1/Mesen_2.2.1_Linux_x64.zip"
    echo "  unzip /tmp/mesen.zip -d /tmp/mesen_extract"
    echo "  cp /tmp/mesen_extract/Mesen ${MESEN_BIN}"
fi

# ---- blargg test ROMs (engine gate, not a game gate) ----
if [ -d "${TEST_ROMS_DIR}" ]; then
    echo ""
    echo "Updating nes-test-roms..."
    git -C "${TEST_ROMS_DIR}" pull --ff-only 2>&1 | tail -1 || echo "  (update failed — continuing with existing checkout)"
else
    echo ""
    echo "Cloning nes-test-roms (blargg suite)..."
    git clone --depth 1 https://github.com/christopherpow/nes-test-roms "${TEST_ROMS_DIR}" 2>&1 | tail -1 \
      || echo "  (clone failed — later run: python3 tools/blargg/run_blargg.py --fetch)"
fi

# ---- Cycle-accurate backend (the default play path) ----
# CMake re-configures and re-runs codegen whenever the ROM, game.toml or the
# engine sources change, so this is also the rebuild command.
echo ""
echo "Configuring cycle-accurate backend..."
cmake -S "${SCRIPT_DIR}" -B "${SCRIPT_DIR}/build-cycle" \
  -DNESRECOMP_ROM="${ROM}" \
  -DNESRECOMP_GAME_CONFIG="${SCRIPT_DIR}/src/game.toml" \
  -DNESRECOMP_HEADLESS=OFF \
  -DNESRECOMP_RECOMP_UI="${RECOMP_UI_DIR}" \
  -DSDL2_DIR=/usr/lib/x86_64-linux-gnu/cmake/SDL2 2>&1
cmake --build "${SCRIPT_DIR}/build-cycle" -j"$(nproc)" 2>&1

# ---- Verify setup ----
echo ""
echo "=== Setup complete ==="
echo ""
echo "Play:          ./build_and_run.sh"
echo "Headless:      ./build_and_run.sh --frames 600 --ram-init zeros --screenshot out.png"
echo ""
echo "=== MesenCE / verification oracle ==="
echo "  Mesen binary: ${MESEN_BIN}"
echo ""
echo "Reference frames with MesenCE:"
echo "  ./tools/frame_gen/run_frames.sh \"${ROM}\" 100 nes_reference"
echo ""
echo "Cycle-backend frames, same window:"
echo "  ./build_and_run.sh --frames 100 --shot-every 1 --screenshot cyc_shots/shot.png"
echo ""