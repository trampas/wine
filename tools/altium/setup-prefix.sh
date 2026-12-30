#!/usr/bin/env bash
# Prepare a new Wine prefix for Altium Designer. See documentation/altium.md.
#
#   WINE=/path/to/build/wine WINEPREFIX=/path/to/new/prefix tools/altium/setup-prefix.sh
#
# Downloads come from WineHQ, GitHub and the sources used by winetricks.
# Altium itself is not included. Re-running is safe.
set -euo pipefail

DXVK_VERSION=2.7.1
DXVK_SHA=d85ce7c79f57ecd765aaa1b9e7007cb875e6fde9f6d331df799bce73d513ce87

die() { echo "error: $*" >&2; exit 1; }
step() { printf '\n== %s\n' "$*"; }

# Use the engine versions this Wine source expects.
addons=$(dirname "$(readlink -f "$0")")/../../dlls/appwiz.cpl/addons.c
version() { sed -n "s/^#define $1 \"\(.*\)\"/\1/p" "$addons"; }
GECKO_VERSION=$(version GECKO_VERSION)
MONO_VERSION=$(version MONO_VERSION)
[[ -n $GECKO_VERSION && -n $MONO_VERSION ]] || die "cannot read engine versions from $addons"

[[ -n ${WINE:-} && -x $WINE ]] || die "set WINE to the wine launcher in the build directory"
[[ -n ${WINEPREFIX:-} ]] || die "set WINEPREFIX to a dedicated prefix"
WINE=$(readlink -f "$(dirname "$WINE")")/$(basename "$WINE")
WINESERVER=${WINESERVER:-$(dirname "$WINE")/server/wineserver}
[[ -x $WINESERVER ]] || WINESERVER=$(dirname "$WINE")/wineserver
[[ -x $WINESERVER ]] || die "wineserver not found, set WINESERVER"
WINETRICKS=${WINETRICKS:-$(command -v winetricks || :)}
[[ -x $WINETRICKS ]] || die "winetricks not found, install it or set WINETRICKS"
for tool in curl unzip cabextract; do
    command -v "$tool" >/dev/null || die "$tool is required"
done
export WINE WINESERVER WINEPREFIX WINEDEBUG=${WINEDEBUG:--all}

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

# Wine installs its HTML and .NET engines from this cache during prefix creation.
step "Downloading Wine Gecko and Wine Mono"
cache=${XDG_CACHE_HOME:-$HOME/.cache}/wine
mkdir -p "$cache"
fetch() {
    [[ -s $cache/$1 ]] && return
    curl -fsSL --retry 3 -o "$tmp/$1" "$2/$1"
    mv "$tmp/$1" "$cache/$1"
}
fetch "wine-gecko-$GECKO_VERSION-x86_64.msi" "https://dl.winehq.org/wine/wine-gecko/$GECKO_VERSION"
fetch "wine-gecko-$GECKO_VERSION-x86.msi" "https://dl.winehq.org/wine/wine-gecko/$GECKO_VERSION"
fetch "wine-mono-$MONO_VERSION-x86.msi" "https://dl.winehq.org/wine/wine-mono/$MONO_VERSION"

step "Creating $WINEPREFIX"
"$WINE" wineboot -u
"$WINESERVER" -w
sys64=$WINEPREFIX/drive_c/windows/system32
sys32=$WINEPREFIX/drive_c/windows/syswow64
fonts=$WINEPREFIX/drive_c/windows/Fonts
[[ -d $sys32 ]] || die "no syswow64 directory, build Wine with --enable-archs=i386,x86_64"

# Prefix creation installs Mono but can leave out Gecko, which Altium's HTML reports need.
if [[ ! -d $sys64/gecko/$GECKO_VERSION/wine_gecko || ! -d $sys32/gecko/$GECKO_VERSION/wine_gecko ]]; then
    step "Installing Wine Gecko"
    for arch in x86_64 x86; do
        "$WINE" msiexec /i "Z:$cache/wine-gecko-$GECKO_VERSION-$arch.msi" /qn
    done
    "$WINESERVER" -w
    [[ -d $sys64/gecko/$GECKO_VERSION/wine_gecko && -d $sys32/gecko/$GECKO_VERSION/wine_gecko ]] ||
        die "Wine Gecko was not installed"
fi

step "Installing fonts and Microsoft runtimes with winetricks"
"$WINETRICKS" -q corefonts tahoma micross calibri cambria candara consolas \
    constantia corbel lucida vcrun2022 gdiplus d3dcompiler_47 riched20

reg_set() { "$WINE" reg add "$1" /v "$2" /t "$3" /d "$4" /f >/dev/null; }
overrides='HKCU\Software\Wine\DllOverrides'

# The native msxml6 crashed X2.EXE in the reference setup.
reg_set "$overrides" msxml6 REG_SZ builtin

step "Installing DXVK $DXVK_VERSION"
if [[ $(cat "$WINEPREFIX/.dxvk-version" 2>/dev/null || :) != "$DXVK_VERSION" ]]; then
    curl -fsSL --retry 3 -o "$tmp/dxvk.tar.gz" \
        "https://github.com/doitsujin/dxvk/releases/download/v$DXVK_VERSION/dxvk-$DXVK_VERSION.tar.gz"
    echo "$DXVK_SHA  $tmp/dxvk.tar.gz" | sha256sum -c --quiet -
    tar -xzf "$tmp/dxvk.tar.gz" -C "$tmp"
    for dll in d3d9 d3d10core d3d11 dxgi; do
        cp --remove-destination "$tmp/dxvk-$DXVK_VERSION/x64/$dll.dll" "$sys64/"
        cp --remove-destination "$tmp/dxvk-$DXVK_VERSION/x32/$dll.dll" "$sys32/"
    done
    echo "$DXVK_VERSION" > "$WINEPREFIX/.dxvk-version"
fi
for dll in d3d9 d3d10core d3d11 dxgi; do reg_set "$overrides" "$dll" REG_SZ native; done

step "Configuring fonts"
subs='HKLM\Software\Microsoft\Windows NT\CurrentVersion\FontSubstitutes'
if [[ -f $fonts/segoeui.ttf ]]; then
    echo "Using the Segoe UI files already in the prefix."
    for name in "Segoe UI" "Segoe UI Semibold" "Segoe UI Light"; do
        "$WINE" reg delete "$subs" /v "$name" /f >/dev/null 2>&1 || :
    done
else
    # Selawik is Microsoft's open source, metric-compatible Segoe UI substitute.
    if [[ ! -f $fonts/selawk.ttf ]]; then
        curl -fsSL --retry 3 -o "$tmp/selawik.zip" \
            https://github.com/microsoft/Selawik/releases/download/1.01/Selawik_Release.zip
        unzip -q -j -o "$tmp/selawik.zip" '*.ttf' -d "$fonts"
    fi
    reg_set "$subs" "Segoe UI" REG_SZ "Selawik"
    reg_set "$subs" "Segoe UI Semibold" REG_SZ "Selawik Semibold"
    reg_set "$subs" "Segoe UI Light" REG_SZ "Selawik Light"
fi
desktop='HKCU\Control Panel\Desktop'
reg_set "$desktop" FontSmoothing REG_SZ 2
reg_set "$desktop" FontSmoothingType REG_DWORD 2
if [[ -n ${ALTIUM_DPI:-} ]]; then reg_set "$desktop" LogPixels REG_DWORD "$ALTIUM_DPI"; fi

"$WINESERVER" -w
step "Prefix ready. Next, run the Altium installer in it."
