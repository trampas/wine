#!/bin/bash
# From the Wine root, compile mutter.c with x86_64-w64-mingw32-gcc first.
# tools/test-xvfb bash tools/tests/bug119_modal_owner_chain/mutter.sh /absolute/path/mutter.exe
# Runs a private headless GNOME Shell with its own Xwayland.
set -u
: "${WINEPREFIX:?Use tools/test-xvfb}"
if [[ -z ${MUTTER_TEST_BUS:-} ]]; then
    # A bus without activatable services keeps desktop daemons out of the test.
    cat >"$TMPDIR/bus.conf" <<BUS
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:tmpdir=$TMPDIR</listen>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
BUS
    MUTTER_TEST_BUS=1 exec dbus-run-session --config-file="$TMPDIR/bus.conf" -- bash "$0" "$@"
fi
root=$PWD
export XDG_SESSION_TYPE=wayland GSETTINGS_BACKEND=keyfile NO_AT_BRIDGE=1
export XDG_CONFIG_HOME=$TMPDIR/cfg XDG_DATA_HOME=$TMPDIR/data XDG_CACHE_HOME=$TMPDIR/cache
mkdir -p "$XDG_CONFIG_HOME/glib-2.0/settings"
# The default in Ubuntu sessions. Pass false as the second argument for upstream's.
printf '[org/gnome/mutter]\nattach-modal-dialogs=%s\n' "${2:-true}" >"$XDG_CONFIG_HOME/glib-2.0/settings/keyfile"
unset DISPLAY XAUTHORITY
gnome-shell --headless --wayland --virtual-monitor 1280x1024 >"$TMPDIR/shell.log" 2>&1 &
shell=$!
app=
trap 'kill $app $shell 2>/dev/null' EXIT
for i in {1..150}; do
    DISPLAY=$(sed -n 's/.*public X11 display \(:[0-9]*\).*/\1/p' "$TMPDIR/shell.log" | head -1)
    [[ $DISPLAY ]] && break
    sleep .1
done
[[ $DISPLAY ]] || { cat "$TMPDIR/shell.log"; exit 2; }
export DISPLAY
XAUTHORITY=$(ls "$TMPDIR"/.mutter-Xwaylandauth.*) && export XAUTHORITY
echo "display $DISPLAY, attach-modal-dialogs $(gsettings get org.gnome.mutter attach-modal-dialogs)"
# The shell starts in the overview, where no window can be active.
overview() { gdbus call --session --dest org.gnome.Shell --object-path /org/gnome/Shell --method "org.freedesktop.DBus.Properties.$1" org.gnome.Shell OverviewActive "${@:2}" 2>&1; }
for i in {1..100}; do
    [[ $(overview Get) == *true* ]] && break
    sleep .1
done
for i in {1..50}; do
    overview Set '<false>' >/dev/null
    [[ $(overview Get) == *false* ]] && break
    sleep .1
done
echo "overview $(overview Get)"
cd "$TMPDIR" || exit 2
"$root/build64/wine" "$1" >modal.log 2>wine.log &
app=$!
failed=0
stack() { xprop -root _NET_CLIENT_LIST_STACKING; }
check() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; failed=1; fi; }
for phase in LATE RELEASED STRAY AMBIGUOUS; do
    for i in {1..600}; do
        grep -q "^$phase" modal.log && break
        kill -0 $app 2>/dev/null || { echo "test program exited before $phase"; exit 2; }
        sleep .1
    done
    read -r _ main dialog < <(grep "^$phase" modal.log | tr -d '\r')
    owner=$(xprop -id "$dialog" WM_TRANSIENT_FOR)
    order=$(stack)
    echo "$phase main=$main dialog=$dialog $owner"
    check 'dialog is managed' '[[ "$order," == *"$dialog,"* ]]'
    if [[ $phase == LATE || $phase == STRAY ]]; then
        check 'owner is the main window' '[[ $owner == *"$main" ]]'
    fi
    if [[ $phase != RELEASED ]]; then
        xdotool windowactivate "$main"
        for i in {1..15}; do
            order=$(stack)
            [[ "$order," == *"$main,"*"$dialog,"* ]] && break
            sleep .1
        done
        sleep .3
        order=$(stack)
        echo "  $order"
        echo "  $(xprop -root _NET_ACTIVE_WINDOW)"
        check 'dialog stays above the activated main window' '[[ "$order," == *"$main,"*"$dialog,"* ]]'
        check 'dialog is active' '[[ $(xprop -root _NET_ACTIVE_WINDOW) == *"$dialog"* ]]'
    fi
    touch "done.$phase"
done
(( failed )) && { echo FAIL; exit 1; }
echo 'PASS: Mutter keeps modal dialogs managed and above disabled owners'
