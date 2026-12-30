# Running Altium Designer with this Wine fork

This branch is Wine 12.0-rc3 plus fixes for problems found while running Altium
Designer on Linux.

Altium Designer is commercial software and is not included. You need your own
installer and license. Neither Altium nor WineHQ supports this setup. Work on
copies of your projects, or keep them under version control.

## Quick start

On Ubuntu or Debian, download the Altium Designer installer from your
[Altium account](https://www.altium.com/products/downloads), then run:

```sh
curl -fLO https://raw.githubusercontent.com/trampas/wine/altium-12.0/tools/altium/install.sh
bash install.sh ~/Downloads/YOUR-ALTIUM-INSTALLER.exe
```

The [script](../tools/altium/install.sh) installs the build tools, builds Wine,
sets up fonts and Microsoft runtimes, runs the Altium installer and adds Altium
Designer to your applications menu. Building Wine takes a while. If something
stops, run the same command again and it continues where it left off.

- On a high-resolution screen add `--dpi 144` or `--dpi 192`.
- Run it with `--update` later to get a newer version of this fork.
- Run it with `--help` for the other options and how to uninstall.

Everything goes in `~/altium-linux`, separate from any Wine you already have.

## What you need

| Item | Requirement |
| --- | --- |
| Linux | x86-64. The script automates Ubuntu and Debian |
| Graphics | A working Vulkan driver. `vulkaninfo --summary` should list your GPU |
| Disk | About 20 GB free, plus your projects |
| Altium Designer | Version 26.5.1 build 12 is the one this fork was developed with |

Development was done on Ubuntu 26.04 with GNOME, Intel graphics and DXVK 2.7.1.
Other versions, distributions and GPUs may work but have not been checked. See
also Altium's
[system requirements](https://www.altium.com/documentation/altium-designer/installation-management/system-requirements).
macOS is experimental, see [macos-testing.md](macos-testing.md).

The rest of this page explains the same steps by hand.

## 1. Build Wine

Install the build dependencies. On Ubuntu or Debian:

```sh
sudo apt install git build-essential flex bison gcc-mingw-w64-x86-64 gcc-mingw-w64-i686 \
  libfreetype-dev libfontconfig-dev libgnutls28-dev libvulkan-dev mesa-vulkan-drivers \
  libx11-dev libxext-dev libxfixes-dev libxcursor-dev libxi-dev libxrandr-dev libxrender-dev \
  libxinerama-dev libxcomposite-dev libgl-dev libegl-dev libdbus-1-dev libpulse-dev \
  libasound2-dev libcups2-dev libudev-dev libkrb5-dev unixodbc-dev \
  curl unzip cabextract vulkan-tools
```

Then build:

```sh
git clone --single-branch --branch altium-12.0 https://github.com/trampas/wine.git
cd wine
mkdir build && cd build
../configure --enable-archs=i386,x86_64
make -j"$(nproc)"
./wine --version
cd ..
```

Check the end of the `configure` output for missing Vulkan, GnuTLS, FreeType
or X11 files before running `make`. Wine runs from the build
directory, so `make install` is not needed and any Wine you already have is
left alone.

## 2. Prepare a prefix

Use a new prefix just for Altium. Install a current
[winetricks](https://github.com/Winetricks/winetricks), then run this from the
source directory:

```sh
export WINE="$PWD/build/wine"
export WINESERVER="$PWD/build/server/wineserver"
export WINEPREFIX="$HOME/altium-prefix"
tools/altium/setup-prefix.sh
```

Keep these three variables set for the remaining steps. The
[script](../tools/altium/setup-prefix.sh) installs Wine Gecko and Wine Mono,
the fonts and Microsoft runtimes Altium needs, and DXVK. By running it you
accept the licenses of the Microsoft packages winetricks downloads. On a
high-resolution display, set `ALTIUM_DPI` first, for example `ALTIUM_DPI=144`
or `192`.

Altium's interface uses Segoe UI, which cannot be redistributed. The script
substitutes Microsoft's open source Selawik font. If hyphens or underscores are
missing from names in Altium dialogs, copy the `segoeui*.ttf` and `segui*.ttf`
files from a Windows machine you are licensed to use into
`$WINEPREFIX/drive_c/windows/Fonts` and run the script again.

## 3. Install Altium

Download the installer from your Altium account. Altium describes both the
online and offline installers in its
[installation guide](https://www.altium.com/documentation/altium-designer/installation-management/installing).

```sh
"$WINE" /path/to/AltiumDesignerSetup.exe
```

Keep the default location under `C:\Program Files\Altium`. The installer also
sets up Microsoft Edge WebView2, a step that fails on unpatched Wine.

## 4. Start Altium

```sh
tools/altium/run.sh
tools/altium/run.sh 'Z:\home\me\boards\Board.PrjPcb'
```

Use the [launcher](../tools/altium/run.sh) instead of starting `X2.EXE`
directly. It passes the flags the embedded Chromium browser needs for sign-in
and turns on the performance options below. Sign-in may open a tab in a browser
window that is already open behind Altium.

| Variable | Launcher value | Effect |
| --- | --- | --- |
| `WINE_D2D_GLYPH_RUN_CACHE` | `1` | Reuse rendered text in the schematic editor |
| `WINE_D2D_GLYPH_RUN_CACHE_SIZE` | `4096` | Number of cached text runs, lower it to save memory |
| `WINE_D2D_DEFERRED` | `1` | Record Direct2D draws together |
| `WINE_VULKAN_WAIT_OFFSCREEN` | `damage` | Show clicks and edits without a one-step lag |
| `WINE_ALTIUM_MODAL_OWNER` | `1` | Keep dialogs above the document they belong to |
| `WINE_ALTIUM_GIT_WAIT` | `1` | Give Git servers time to answer during a clone |

If something renders incorrectly, set the first, third or fourth to `0` for one
launch to see which one is involved.

## What this fork fixes

These are the changes most relevant to Altium. Use
`git log origin/altium-12.0 --author=Trampas` in a full clone for the list.

| Area | Problem in unpatched Wine | Fix |
| --- | --- | --- |
| Installer | WebView2 setup times out | `combase` reads the correct `ServiceParameters` value |
| Sign-in | Long sign-in URLs crash `start` | Bounds checks in `start` |
| Altium 365 | Addresses beginning with `//` are mangled | URL handling in `kernelbase` |
| 3D and PCB views | Crash when creating a Vulkan swapchain | `win32u` preserves the caller's options |
| Keyboard | Altium stops receiving keys under Xwayland | Different focus model in `winex11` |
| Dialogs | Dialogs open behind their parent or cannot be reached | Owner chain handling in `winex11` |
| Routing display | Overlay appears at the corner of the desktop | Child window coordinates in `winex11` and `win32u` |
| Reports | Report tabs are blank because fonts are not found | `dwrite` includes unregistered fonts |
| Images | Uncompressed DDS images fail to load | Decoder in `windowscodecs` |
| Speed | Slow text, drawing, file lookup and memory allocation | Caching and batching in `d2d1`, `dwrite`, `win32u` and `ntdll` |

Wine 12.0 has its own versions of several earlier fixes from this fork,
including the raw RSA support Altium needs to start.

## Altium hotfixes

Some problems are in Altium itself, and several also occur on Windows. Fixes
for those are kept separately in
[trampas/altium-hotfixes](https://github.com/trampas/altium-hotfixes). **That
repository is private, so the link shows a 404 page until the maintainer gives
your GitHub account access.** Altium runs on this Wine fork without them.

The hotfixes work only with Altium 26.5.1 build 12. The tools check file hashes
and refuse to change any other version. They contain no Altium files and patch
your own installed copy, with a backup and a restore command.

Changes to files on disk:

| Name | What it does |
| --- | --- |
| `hud` | Keeps the routing display with the PCB window instead of at the desktop corner |
| `schematic` | Stops the schematic selection highlight from lagging one click behind |
| `browser-close`, `browser-get` | Prevent an error when closing a report or web page that is still loading |
| `properties` | Avoids rebuilding the Properties panel repeatedly while routing |
| `hidden-panels` | Optional. Stops collapsed panels from processing every PCB change |
| `material-lookup` | Speeds up one internal PCB lookup. No visible improvement has been measured |
| Lazy Properties views | Optional. Builds Properties views when first used instead of at project opening |

Changes applied in memory at launch:

| Name | What it does |
| --- | --- |
| Via loop removal | Keeps a via in a pad from being deleted when a trace connects to it. Testing on a live board is not finished |
| BGA snapping | Snaps a via to the center of the pad |
| Parent dialog | Suppresses the "has no parent window" error |
| Selection repaint | Shows a PCB selection on the first click |
| PCB and schematic invalidation | Skips duplicate redraw requests while routing and editing |
| PCB view state | Loads long saved 2D and 3D view settings faster |
| Git status | Avoids repeated Git scans caused by Linux file metadata |

With access, follow the guide in `versions/26.5.1.12/README.md` there. Close
Altium and back up its folder first. Changing program files can affect your
Altium support and may be restricted by your license agreement, so check it
before applying them.

These are unofficial. Altium's own updates are listed in its
[release notes](https://www.altium.com/documentation/altium-designer/public-release-notes).

## Known problems

- Altium can hang while closing. Once your work is saved, `"$WINESERVER" -k`
  ends everything running in this prefix.
- The routing display can stay in place when the Altium window is moved, or
  appear over other applications.
- Large PCB files are slow to open. This also happens on Windows.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Altium exits at the splash screen or during sign-in | Start it with `tools/altium/run.sh` |
| 3D view is black, or Direct3D errors appear | Check `vulkaninfo --summary` and update the graphics driver |
| Boxes instead of letters, or missing hyphens | See the Segoe UI note in step 2 |
| Text is too small or too large | Run the setup script again with `ALTIUM_DPI` set |

To collect a log, run `WINEDEBUG=+seh tools/altium/run.sh 2>altium.log`. Logs can
contain file paths, project names and account details, so read them before
sharing. Include the output of `git rev-parse HEAD`, your Altium version,
distribution and GPU with any report.
