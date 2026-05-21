#!/usr/bin/env bash
set -euo pipefail

WINE_ROOT=${WINE_ROOT:-/workspaces/wine}
WINE_BIN=${WINE_BIN:-"$WINE_ROOT/build64/loader/wine"}
CC=${CC:-x86_64-w64-mingw32-gcc}
TMP_DIR=${TMP_DIR:-/tmp/bug119-modal-owner-chain}
SRC="$WINE_ROOT/tools/tests/bug119_modal_owner_chain/repro_modal_owner_chain.c"
EXE="$TMP_DIR/repro_modal_owner_chain.exe"
LOG="$TMP_DIR/repro.log"

mkdir -p "$TMP_DIR"

if ! command -v xprop >/dev/null 2>&1; then
    echo "missing_xprop=1"
    exit 2
fi

if ! command -v "$CC" >/dev/null 2>&1; then
    echo "missing_compiler=$CC"
    exit 2
fi

"$CC" -mconsole -O2 -o "$EXE" "$SRC" -luser32 -lkernel32

"$WINE_BIN" "$EXE" >"$LOG" 2>&1 &
WINE_PID=$!
trap 'kill "$WINE_PID" >/dev/null 2>&1 || true' EXIT

for _ in $(seq 1 80); do
    if grep -q 'READY' "$LOG"; then
        break
    fi
    sleep 0.1
done

if ! grep -q 'READY' "$LOG"; then
    echo "ready_timeout=1"
    cat "$LOG"
    exit 3
fi

PREFS_XID=$(awk '/^prefs_hwnd=/{for(i=1;i<=NF;i++) if($i ~ /^prefs_xid=/){gsub(/\r/, "", $i); sub(/^prefs_xid=/, "", $i); print $i; exit}}' "$LOG")
FILEDLG_XID=$(awk '/^filedlg_hwnd=/{for(i=1;i<=NF;i++) if($i ~ /^filedlg_xid=/){gsub(/\r/, "", $i); sub(/^filedlg_xid=/, "", $i); print $i; exit}}' "$LOG")

if [[ -z "$PREFS_XID" || -z "$FILEDLG_XID" ]]; then
    echo "parse_failed=1"
    cat "$LOG"
    exit 3
fi

PREFS_STATE=$(xprop -id "$PREFS_XID" _NET_WM_STATE 2>/dev/null || true)
FILEDLG_STATE=$(xprop -id "$FILEDLG_XID" _NET_WM_STATE 2>/dev/null || true)

echo "prefs_state=$PREFS_STATE"
echo "filedlg_state=$FILEDLG_STATE"

if [[ "$PREFS_STATE" != *"_NET_WM_STATE_ABOVE"* ]]; then
    echo "expectation_failed=prefs_missing_above"
    exit 4
fi

if [[ "$FILEDLG_STATE" != *"_NET_WM_STATE_ABOVE"* ]]; then
    echo "expectation_failed=filedlg_missing_above"
    exit 5
fi

echo "result=pass"
