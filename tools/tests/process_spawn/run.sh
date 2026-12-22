#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
x86_64-w64-mingw32-gcc -Wall -Wextra -O2 tools/tests/process_spawn/spawn.c -o "$work/spawn.exe"
tools/test-xvfb build64/wine "$work/spawn.exe"
