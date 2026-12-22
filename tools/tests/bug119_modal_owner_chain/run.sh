#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
src=tools/tests/bug119_modal_owner_chain/repro_modal_owner_chain.c
"${CC:-x86_64-w64-mingw32-gcc}" -Wall -Wextra -mconsole -O2 -o "$work/repro.exe" "$src" -luser32 -lkernel32

tools/test-xvfb bash -s -- "${WINE_BIN:-build64/wine}" "$work/repro.exe" <<'CHECK'
set -euo pipefail
LOG="$TMPDIR/repro.log"
command -v xprop >/dev/null
command -v fluxbox >/dev/null
fluxbox >"$TMPDIR/fluxbox.log" 2>&1 &
for _ in $(seq 1 50); do
    if xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL; then break; fi
    sleep 0.1
done
xprop -root _NET_SUPPORTED | grep -q _NET_WM_STATE_MODAL || { cat "$TMPDIR/fluxbox.log"; exit 2; }
"$1" "$2" >"$LOG" 2>&1 &
WINE_PID=$!
trap 'kill "$WINE_PID" >/dev/null 2>&1 || true' EXIT

for _ in $(seq 1 600); do
    if [[ -f "$LOG" ]] && grep -q 'READY' "$LOG"; then
        break
    fi
    sleep 0.1
done

if ! grep -q 'READY' "$LOG"; then
    echo "ready_timeout=1"
    cat "$LOG"
    exit 3
fi

# The disabled owner chain must constrain the dialog without making
# any of the windows globally topmost.
get_xid()
{
    local xid
    xid=$(awk -v name="$1_xid" '$2 ~ "^" name "=" {sub(/.*=/,"",$2); sub(/\r$/,"",$2); print $2}' "$LOG")
    [[ "$xid" =~ ^0x[0-9a-f]+$ && "$xid" != 0x0 ]] || return 1
    echo "$xid"
}

owner=$(get_xid coord)
for name in prefs redirector filedlg; do
    xid=$(get_xid "$name")
    props=$(xprop -id "$xid" WM_TRANSIENT_FOR _NET_WM_STATE)
    echo "$name ($xid) $props"
    [[ "$props" == *"_NET_WM_STATE_ABOVE"* ]] && exit 4
    [[ "$props" == *"window id # $owner"$'\n'* ]] || exit 5
    owner=$xid
done
[[ "$props" == *"_NET_WM_STATE_MODAL"* ]] || exit 6
echo "result=pass"
CHECK
