#!/bin/bash
# From the Wine root, compile nested.c with x86_64-w64-mingw32-gcc first.
# tools/test-xvfb bash tools/tests/bug119_modal_owner_chain/nested.sh /absolute/path/nested.exe
set -eu
: "${WINEPREFIX:?Use tools/test-xvfb}"
fluxbox >"$TMPDIR/fluxbox.log" 2>&1 &
wm=$!
trap 'kill "$wm" 2>/dev/null || true' EXIT
for i in {1..80}; do
    if xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL; then break; fi
    sleep .1
done
xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL
WINE_ALTIUM_MODAL_OWNER=1 build64/wine "$1" >"$TMPDIR/modal.log" &
app=$!
for i in {1..600}; do
    if grep -q READY "$TMPDIR/modal.log"; then break; fi
    kill -0 "$app" || exit 2
    sleep .1
done
read -r ready helper main outer inner leaf < <(tr -d '\r' <"$TMPDIR/modal.log")
[[ "$ready" == READY ]]
echo "helper=$helper main=$main outer=$outer inner=$inner leaf=$leaf"
parent=$main
for dialog in "$outer" "$inner" "$leaf"; do
    prop=$(xprop -id "$dialog" WM_TRANSIENT_FOR _NET_WM_STATE)
    echo "$dialog $prop"
    [[ "$prop" == *"window id # $parent"$'\n'* ]]
    [[ "$prop" == *"_NET_WM_STATE_MODAL"* && "$prop" != *"_NET_WM_STATE_ABOVE"* ]]
    parent=$dialog
done
xdotool windowactivate "$main"
sleep .5
order=$(xprop -root _NET_CLIENT_LIST_STACKING)
echo "$order"
[[ "$order" == *"$main"*"$outer"*"$inner"*"$leaf"* ]]
wait "$app"
echo 'PASS: nested helper dialogs stay above disabled owners'
