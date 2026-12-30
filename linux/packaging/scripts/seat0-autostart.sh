#!/bin/sh
set -eu
base=${XDG_RUNTIME_DIR:?}
mode=${1:-start}
[ -r /etc/pixovue/pixovue.conf ] || exit 1
grep -Fxq "PIXOVUE_ALLOWED_CLIENT_UID=$(id -u)" /etc/pixovue/pixovue.conf || exit 1
[ ! -e /etc/pixovue/maintenance ] && [ ! -e "$base/pixovue-maintenance" ] || exit 1
if [ "$mode" = check ] || [ "$mode" = resume ]; then
    [ -r "$base/pixovue-seat" ] || exit 1
    read -r session < "$base/pixovue-seat"
else
    session=${XDG_SESSION_ID:-}
fi
case "$session" in ''|*[!a-zA-Z0-9_-]*) exit 1 ;; esac
field() { loginctl show-session "$session" -p "$1" --value 2>/dev/null || true; }
[ "$(field Seat)" = seat0 ] && [ "$(field Remote)" = no ] &&
    [ "$(field Active)" = yes ] && [ "$(field User)" = "$(id -u)" ] || exit 1
[ "$mode" != check ] || exit 0
if [ "$mode" = start ]; then
    printf '%s\n' "$session" > "$base/pixovue-seat.tmp"
    mv "$base/pixovue-seat.tmp" "$base/pixovue-seat"
    systemctl --user import-environment DISPLAY WAYLAND_DISPLAY XAUTHORITY XDG_SESSION_TYPE
fi
systemctl --user start pixovue-display.target
