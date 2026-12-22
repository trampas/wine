# Testing this Wine fork on macOS

This branch is based on Wine 11.9 (0c0d2643208). The first goal is to
check the build, process startup, font discovery and Direct2D rendering
with the Mac driver. Linux process spawning and X11 window management
have separate code paths. The Linux test runner requires systemd and Xvfb.

## Build from source

Use a disposable Mac test account or VM. The example assumes an x86_64
build environment for x86_64 Windows programs. On Apple Silicon, record
the shell and compiler architectures. A native arm64 build exercises a
different target. Check the [Wine build requirements](../README.md),
including Xcode command line tools, make, flex, bison and a compatible
Windows PE compiler such as MinGW-w64. Review the configure output for
missing dependencies and Mac driver support before continuing.

```sh
git clone --single-branch --branch macos-test-20261222 https://github.com/trampas/wine.git wine-mac
cd wine-mac
git rev-parse HEAD
sw_vers
uname -m
clang --version
mkdir build-mac
cd build-mac
../configure --enable-win64
make -j2
```

## Smoke test

Run from the build directory in the same shell. Use a new prefix for
each build. Stop if creating the temporary directory fails.

```sh
test_dir=$(mktemp -d) || exit 1
export WINEPREFIX="$test_dir/prefix"
./wine --version
./wine cmd /c ver
./wine start /wait cmd /c exit 37
echo "$?"  # Expected 37
./wine notepad
```

In Notepad, type text, change fonts, resize the window and check that
menus and modal dialogs work. Close it before continuing. For a Direct2D
application, compare the default run with a second launch using
`WINE_D2D_DEFERRED=1`. Use a copy of the same test document. Look for
missing glyphs, stale regions after scrolling and changes in redraw time.
The repository contains Wine source. Supply any application and test
data separately. Start with Wine's built-in libraries.

## Report results

Include the commit, macOS version, CPU, shell architecture, compiler
target, configure flags and the first failing command. For a build
failure, include the first error and relevant excerpts of config.log.
For a runtime issue, include steps to reproduce, expected and observed
behavior, and whether a fresh prefix changes the result. Redact private
paths, credentials and application data before sharing logs.
