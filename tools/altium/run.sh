#!/usr/bin/env bash
# Launch Altium Designer from a prepared prefix. See documentation/altium.md.
#
#   WINE=/path/to/build/wine WINEPREFIX=/path/to/prefix tools/altium/run.sh [project ...]
#
# Every setting below can be overridden from the environment.
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }

[[ -n ${WINE:-} && -x $WINE ]] || die "set WINE to the wine launcher in the build directory"
[[ -n ${WINEPREFIX:-} && -d $WINEPREFIX ]] || die "set WINEPREFIX to the prepared prefix"

if [[ -z ${ALTIUM_DIR:-} ]]; then
    for dir in "$WINEPREFIX/drive_c/Program Files/Altium/"AD*; do
        if [[ -f $dir/X2.EXE ]]; then ALTIUM_DIR=$dir; break; fi
    done
fi
[[ -n ${ALTIUM_DIR:-} && -f $ALTIUM_DIR/X2.EXE ]] || die "X2.EXE not found, set ALTIUM_DIR"

here=$(dirname "$(readlink -f "$0")")
export WINEPREFIX ALTIUM_DIR
export WINEDEBUG=${WINEDEBUG:-fixme-all,err-winediag}
export DXVK_CONFIG_FILE=${DXVK_CONFIG_FILE:-$here/dxvk.conf}

# Opt-in behavior in this Wine fork. Set a variable to 0 to turn it off.
export WINE_D2D_GLYPH_RUN_CACHE=${WINE_D2D_GLYPH_RUN_CACHE:-1}
export WINE_D2D_GLYPH_RUN_CACHE_SIZE=${WINE_D2D_GLYPH_RUN_CACHE_SIZE:-4096}
export WINE_D2D_DEFERRED=${WINE_D2D_DEFERRED:-1}
export WINE_VULKAN_WAIT_OFFSCREEN=${WINE_VULKAN_WAIT_OFFSCREEN:-damage}
export WINE_ALTIUM_MODAL_OWNER=${WINE_ALTIUM_MODAL_OWNER:-1}
export WINE_ALTIUM_GIT_WAIT=${WINE_ALTIUM_GIT_WAIT:-1}

# The embedded Chromium used for sign-in crashes with its Windows sandbox
# enabled under Wine, and loses track of its browser across processes.
export CEF_DISABLE_SANDBOX=1
cef=(--no-sandbox --disable-gpu-sandbox --disable-gpu --disable-software-rasterizer
     --disable-features=VizDisplayCompositor --single-process)

cd "$ALTIUM_DIR"
exec "$WINE" "$ALTIUM_DIR/X2.EXE" "$@" "${cef[@]}"
