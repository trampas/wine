#!/usr/bin/env bash
# Supply a directory containing x64 DXVK d3d11.dll and dxgi.dll.
set -euo pipefail
dxvk=$(realpath "${1:?Usage: run.sh DXVK_DIRECTORY}")
cd "$(dirname "$0")/../../.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp "$dxvk"/{d3d11,dxgi}.dll "$work/"
x86_64-w64-mingw32-g++ -Wall -O2 -static tools/tests/selection_present/selection.cpp \
    -o "$work/selection.exe" -ld3d11 -ldxgi -lgdi32 -luser32
WINE_TEST_DISABLE_RANDR=1 tools/test-xvfb bash -ec '
    export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d11,dxgi=n"
    export DXVK_LOG_LEVEL=error DXVK_LOG_PATH="$TMPDIR" WINE_VULKAN_WAIT_OFFSCREEN=damage
    build64/wine "$1"
' selection "$work/selection.exe"
