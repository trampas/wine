# Modal stacking on X11 and Xwayland

A framework can disable the document, give its editor a hidden Win32
owner and give its error dialog a different, empty application window as
owner. The window manager then sees three unrelated windows. Setting
`_NET_WM_STATE_MODAL` alone leaves the error above the helper while the
document covers both. Restored window positions can independently place
the error outside the current monitor layout.

## Previous changes

* 1d18ce7d641 and 57498422a13 used global ABOVE promotion, first for
  direct owners and then for an owner chain. This also raised dialogs over
  other applications. The separate topmost propagation work in 5d1f22d1513
  and a4cb386505e addresses explicit topmost requests.
* 7e9db02b647 addressed Xwayland keyboard focus. A window can receive focus
  while it is still obscured or outside the desktop.
* b7dc0a08f64 added an opt-in visible owner fallback and coordinated
  minimization. c71013a6510 handled nested dialogs when the disabled
  windows already formed a chain. Neither refreshed an already mapped
  editor when the framework disabled the document later.

## Current behavior

Wine keeps the native owner and uses a visible owner for X11 transient
stacking. If the native chain ends in a hidden or empty helper, Wine looks
for a single chain of disabled visible windows on the same UI thread.
It skips tools, descendants and new minimized candidates. An existing
link survives minimization so the window can return with its owner. An unowned application
window also requires a disabled, empty nonactivating tool window on that
thread. This is a heuristic. Independent disabled windows can be ambiguous,
so Wine leaves the native relationship in place in that case.

Enable and disable transitions refresh the affected transient and modal
hints. The legacy variable `WINE_ALTIUM_MODAL_OWNER=0` disables inference
for troubleshooting. No setting is needed to enable it. Explicit topmost
requests and the Xwayland focus model are unchanged.

Only managed windows that are mapped in X can become an inferred owner.
Win32 also reports empty windows and layered windows without attributes
as visible. A disabled one used to make the choice ambiguous, which left
the dialog attached to the 1x1 helper and below the document.

Mutter unmanages a mapped dialog when its owner changes and either owner
attaches modal dialogs (`attach-modal-dialogs`, enabled in Ubuntu). It
does not manage a frameless window again. Wine withdraws and maps the
dialog to change its owner, and keeps an inferred owner that is enabled
again until the dialog closes.

When the window manager activates a disabled window, Wine redirects the
focus to the active dialog and also raises it. This covers dialogs whose
owner cannot be inferred.

A quick minimize and restore can remove WM_STATE before Wine reads a
queued property change. Wine ignores the failed read and processes the
deletion event so a pending restore is preserved.

Win32u checks the proposed rectangle when an activating window with a
disabled native owner is first shown. It centers a wholly off-screen
dialog in the nearest work area. Windows intersecting any monitor,
nonactivating tools and later moves keep their requested positions.

## Regression checks

Run from the Wine root with build64 built. The original visible chain
uses Fluxbox. The extended test uses Openbox, xprop and xdotool. Fluxbox
in this environment advertises MODAL but ignores changes to that state
on already mapped windows. Pass an absolute Openbox launcher path as the
second argument to nested.sh if it is outside PATH.

```sh
dir=tools/tests/bug119_modal_owner_chain
work=$(mktemp -d)
x86_64-w64-mingw32-gcc -Wall -Wextra -O2 "$dir/nested.c" -o "$work/nested.exe"
tools/test-xvfb bash "$dir/nested.sh" "$work/nested.exe"
bash "$dir/run.sh"
```

mutter.sh runs a private headless GNOME Shell. It takes the value of
attach-modal-dialogs as an optional second argument, true by default.

```sh
x86_64-w64-mingw32-gcc -Wall -Wextra -O2 "$dir/mutter.c" -o "$work/mutter.exe"
tools/test-xvfb bash "$dir/mutter.sh" "$work/mutter.exe"
```

run.sh invokes tools/test-xvfb internally. The extended test
checks native owners, modal hints, transient relationships, stacking after
document activation, placement on a monitor and removal of stale hints.
The Openbox and Fluxbox tests cannot confirm the behavior of Mutter.
