#!/usr/bin/env bash
# Set up Altium Designer on Linux with one script.
#
#   bash install.sh [options] [AltiumInstaller.exe]
#
# It installs the build tools, builds the Wine fork from
# https://github.com/trampas/wine, prepares a Wine prefix, runs the Altium
# installer and adds an "Altium Designer" menu entry.
#
# You need Ubuntu or Debian on x86-64, a GPU with a Vulkan driver, about 20 GB
# of free disk space, and your own Altium installer and license. Building Wine
# takes a while. If anything stops, run the script again to continue.
#
# Options:
#   --dpi N       display scaling: 96 normal, 144 for 150%, 192 for 200%
#   --jobs N      parallel compile jobs (default: based on CPU and memory)
#   --skip-deps   do not install packages with apt
#   --update      fetch and build the latest version of the fork
#   --help        show this text
#
# Everything goes in ~/altium-linux. Set ALTIUM_HOME to change that. To
# uninstall, delete that directory, ~/.local/bin/altium and
# ~/.local/share/applications/altium-designer.desktop. Your Altium install and
# any files saved on its C: drive are in ~/altium-linux/prefix.
set -euo pipefail

REPO=${ALTIUM_WINE_REPO:-https://github.com/trampas/wine.git}
BRANCH=${ALTIUM_WINE_BRANCH:-altium-12.0}
ALTIUM_HOME=${ALTIUM_HOME:-$HOME/altium-linux}
DOWNLOAD_PAGE=https://www.altium.com/products/downloads

packages=(git build-essential flex bison gcc-mingw-w64-x86-64 gcc-mingw-w64-i686
    libfreetype-dev libfontconfig-dev libgnutls28-dev libvulkan-dev mesa-vulkan-drivers
    libx11-dev libxext-dev libxfixes-dev libxcursor-dev libxi-dev libxrandr-dev
    libxrender-dev libxinerama-dev libxcomposite-dev libgl-dev libegl-dev libdbus-1-dev
    libpulse-dev libasound2-dev libcups2-dev libudev-dev libkrb5-dev unixodbc-dev
    curl unzip cabextract vulkan-tools)

die() { printf '\nerror: %s\n' "$*" >&2; exit 1; }
step() { printf '\n==> %s\n' "$*"; }

dpi='' jobs='' skip_deps=0 update=0 installer=''
while (( $# )); do
    case $1 in
        --dpi) dpi=${2:-}; shift 2 || die "--dpi needs a number" ;;
        --jobs) jobs=${2:-}; shift 2 || die "--jobs needs a number" ;;
        --skip-deps) skip_deps=1; shift ;;
        --update) update=1; shift ;;
        -h|--help) sed -n '2,/^set -euo/{/^set/d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        -*) die "unknown option $1, try --help" ;;
        *) installer=$1; shift ;;
    esac
done
[[ -z $dpi || $dpi =~ ^[1-9][0-9]+$ ]] || die "--dpi needs a number such as 144"
[[ -z $jobs || $jobs =~ ^[1-9][0-9]*$ ]] || die "--jobs needs a number"
if [[ -n $installer ]]; then
    [[ -f $installer ]] || die "installer not found: $installer"
    installer=$(readlink -f "$installer")
fi

(( EUID )) || die "run this as your normal user, not with sudo"
[[ $(uname -sm) == "Linux x86_64" ]] || die "this needs Linux on x86-64"

src=$ALTIUM_HOME/wine
build=$src/build
export WINE=$build/wine WINESERVER=$build/server/wineserver WINEPREFIX=$ALTIUM_HOME/prefix
mkdir -p "$ALTIUM_HOME"

if [[ ! -x $WINESERVER ]]; then
    free_gb=$(( $(df --output=avail -k "$ALTIUM_HOME" | tail -1) / 1048576 ))
    (( free_gb >= 20 )) || die "$ALTIUM_HOME has $free_gb GB free, 20 GB is needed"
fi

if (( ! skip_deps )); then
    step "Installing build tools (this asks for your password)"
    command -v apt-get >/dev/null ||
        die "only Ubuntu and Debian are automated. Install the equivalents of these
packages, then run again with --skip-deps:
${packages[*]}"
    sudo apt-get update
    sudo apt-get install -y "${packages[@]}"
fi

if command -v vulkaninfo >/dev/null && ! vulkaninfo --summary >/dev/null 2>&1; then
    echo "warning: no working Vulkan driver found. Altium's PCB view needs one." >&2
fi

if [[ ! -d $src/.git ]]; then
    step "Downloading the Wine source"
    git clone --depth 1 --single-branch --branch "$BRANCH" "$REPO" "$src"
elif (( update )); then
    step "Updating the Wine source"
    git -C "$src" fetch --depth 1 origin "$BRANCH"
    git -C "$src" checkout -q --detach FETCH_HEAD
fi

rev=$(git -C "$src" rev-parse HEAD)
if [[ $(cat "$build/.altium-built" 2>/dev/null || :) != "$rev" ]]; then
    step "Building Wine (go and have a coffee)"
    if [[ -z $jobs ]]; then
        # Allow roughly 1.5 GB of memory for each job.
        jobs=$(( $(awk '/^MemAvailable/ {print $2}' /proc/meminfo) / 1572864 ))
        (( jobs <= $(nproc) )) || jobs=$(nproc)
        (( jobs >= 1 )) || jobs=1
    fi
    mkdir -p "$build"
    cd "$build"
    log=$ALTIUM_HOME/build.log
    echo "Using $jobs jobs. Details are in $log"
    if ! { ../configure --enable-archs=i386,x86_64 && make -j"$jobs"; } > "$log" 2>&1; then
        grep -E 'error:|\*\*\*' "$log" | head -5 >&2 || :
        tail -5 "$log" >&2
        die "the build failed, see $log"
    fi
    for lib in SONAME_LIBVULKAN SONAME_LIBGNUTLS SONAME_LIBFREETYPE; do
        grep -q "^#define $lib " include/config.h || die "Wine was built without ${lib#SONAME_}, see $log"
    done
    echo "$rev" > .altium-built
    cd - >/dev/null
fi
"$WINE" --version

if [[ ! -f $WINEPREFIX/.altium-ready ]]; then
    step "Preparing the Windows environment (downloads fonts and Microsoft runtimes)"
    # Distribution packages of winetricks are often too old.
    if [[ ! -x $ALTIUM_HOME/winetricks ]]; then
        curl -fsSL --retry 3 -o "$ALTIUM_HOME/winetricks.tmp" \
            https://raw.githubusercontent.com/Winetricks/winetricks/master/src/winetricks
        chmod +x "$ALTIUM_HOME/winetricks.tmp"
        mv "$ALTIUM_HOME/winetricks.tmp" "$ALTIUM_HOME/winetricks"
    fi
    WINETRICKS=$ALTIUM_HOME/winetricks ALTIUM_DPI=$dpi "$src/tools/altium/setup-prefix.sh"
    touch "$WINEPREFIX/.altium-ready"
elif [[ -n $dpi ]]; then
    "$WINE" reg add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d "$dpi" /f >/dev/null
fi

installed() { compgen -G "$WINEPREFIX/drive_c/Program Files/Altium/AD*/X2.EXE" >/dev/null; }

if ! installed && [[ -n $installer ]]; then
    step "Running the Altium installer (keep the default folder)"
    "$WINE" "$installer" || :
    "$WINESERVER" -w
fi

step "Adding the launcher"
mkdir -p "$HOME/.local/bin" "$HOME/.local/share/applications"
cat > "$HOME/.local/bin/altium" <<LAUNCH
#!/bin/sh
export WINE='$WINE' WINESERVER='$WINESERVER' WINEPREFIX='$WINEPREFIX'
exec '$src/tools/altium/run.sh' "\$@"
LAUNCH
chmod +x "$HOME/.local/bin/altium"
cat > "$HOME/.local/share/applications/altium-designer.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Altium Designer
Exec="$HOME/.local/bin/altium"
Categories=Graphics;Engineering;
StartupWMClass=x2.exe
DESKTOP

if installed; then
    step "Done. Start Altium Designer from your applications menu, or run ~/.local/bin/altium"
else
    cat <<NEXT

==> Wine is ready. Altium Designer is not installed yet.

1. Sign in at $DOWNLOAD_PAGE and download the Altium Designer installer.
2. Run:  bash $src/tools/altium/install.sh --skip-deps ~/Downloads/YOUR-INSTALLER.exe
NEXT
fi
echo "Help and known problems: $src/documentation/altium.md"
