#!/bin/bash
# From the Wine root, compile nested.c with x86_64-w64-mingw32-gcc first.
# tools/test-xvfb bash tools/tests/bug119_modal_owner_chain/nested.sh /absolute/path/nested.exe
set -eu
: "${WINEPREFIX:?Use tools/test-xvfb}"
"${2:-openbox}" >"$TMPDIR/wm.log" 2>&1 &
wm=$!
trap 'kill "$wm" 2>/dev/null || true' EXIT
for i in {1..80}; do
    if xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL; then break; fi
    sleep .1
done
xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL
unset WINE_ALTIUM_MODAL_OWNER
build64/wine "$1" >"$TMPDIR/modal.log" &
app=$!
for i in {1..600}; do
    if grep -q READY "$TMPDIR/modal.log"; then break; fi
    kill -0 "$app" || exit 2
    sleep .1
done
read -r ready helper main outer inner leaf < <(tr -d '\r' <"$TMPDIR/modal.log")
[[ "$ready" == READY ]]
echo "helper=$helper main=$main outer=$outer inner=$inner leaf=$leaf"
check_parent()
{
    prop=$(xprop -id "$1" WM_TRANSIENT_FOR _NET_WM_STATE)
    echo "$1 $prop"
    [[ "$prop" == *"window id # $2"$'\n'* ]]
    [[ "$prop" == *"_NET_WM_STATE_MODAL"* && "$prop" != *"_NET_WM_STATE_ABOVE"* ]]
}
parent=$main
for dialog in "$outer" "$inner" "$leaf"; do
    check_parent "$dialog" "$parent"
    parent=$dialog
done
xdotool windowactivate "$main"
sleep .5
order=$(xprop -root _NET_CLIENT_LIST_STACKING)
echo "$order"
[[ "$order" == *"$main"*"$outer"*"$inner"*"$leaf"* ]]
wait_phase()
{
    for i in {1..100}; do
        if grep -q "^$1" "$TMPDIR/modal.log"; then
            awk -v key="$1" '$1 == key {print $2}' "$TMPDIR/modal.log" | tr -d '\r'
            return
        fi
        kill -0 "$app" || return 2
        sleep .1
    done
    return 1
}
editor=$(wait_phase LATE)
check_parent "$editor" "$main"
error=$(wait_phase MIXED)
check_parent "$editor" "$main"
check_parent "$error" "$editor"
xdotool windowactivate "$main"
sleep .3
order=$(xprop -root _NET_CLIENT_LIST_STACKING)
echo "$order"
[[ "$order" == *"$main"*"$editor"*"$error"* ]]
appdialog=$(wait_phase UNOWNED)
check_parent "$appdialog" "$main"
wait_phase RELEASED
prop=$(xprop -id "$appdialog" WM_TRANSIENT_FOR _NET_WM_STATE)
echo "$prop"
[[ "$prop" != *"window id #"* && "$prop" != *"_NET_WM_STATE_MODAL"* ]]
wait "$app"
echo 'PASS: nested helper dialogs stay above disabled owners'
