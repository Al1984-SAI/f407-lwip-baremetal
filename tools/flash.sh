#!/usr/bin/env bash
# Build the Release firmware and flash it to the board through J-Link (SWD).
#
# Usage (MSYS2 shell):  tools/flash.sh
# J-Link path can be overridden:  JLINK=/c/path/to/JLink.exe tools/flash.sh
#
# Only the sectors covered by the image are erased and programmed: no full
# chip erase, option bytes and read protection are left untouched.
set -euo pipefail

# Run from the repository root: tools/flash.jlink uses a relative .hex path
cd "$(dirname "$0")/.."

JLINK="${JLINK:-/c/Program Files/SEGGER/JLink_V1012/JLink.exe}"
BUILD_DIR="build-release"
HEX="$BUILD_DIR/f407-lwip-baremetal.hex"

# A failed build stops the script here (set -e), before anything is flashed
cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR"

if [ ! -f "$HEX" ]; then
    echo "flash.sh: $HEX not found after the build" >&2
    exit 1
fi
if [ ! -x "$JLINK" ]; then
    echo "flash.sh: JLink.exe not found at '$JLINK', set JLINK" >&2
    exit 1
fi

"$JLINK" -device STM32F407VE -if SWD -speed 4000 -autoconnect 1 \
         -ExitOnError 1 -CommanderScript tools/flash.jlink
