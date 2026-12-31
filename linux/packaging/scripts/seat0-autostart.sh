#!/bin/sh
# Run only for the enrolled user's active, local graphical session.
set -eu
base=${XDG_RUNTIME_DIR:?}
mode=${1:-start}
uid=$(id -u)
[ -r /etc/pixovue/pixovue.conf ] || exit 1
grep -Fxq "PIXOVUE_ALLOWED_CLIENT_UID=$uid" /etc/pixovue/pixovue.conf || exit 1
[ ! -e /etc/pixovue/maintenance ] && [ ! -e "$base/pixovue-maintenance" ] || exit 1
case "$mode" in
    check|resume)
        [ -r "$base/pixovue-seat" ] || exit 1
        read -r session < "$base/pixovue-seat" ;;
    start)
        # A systemd-generated XDG autostart unit may have display variables
        # without a logind session ID. Never replace an explicit session.
        [ -z "${SSH_CONNECTION:-}${SSH_TTY:-}" ] || exit 1
        session=${XDG_SESSION_ID:-}
        if [ -z "$session" ]; then
            session=$(loginctl show-seat seat0 -p ActiveSession --value)
        fi ;;
    *) exit 2 ;;
esac
case "$session" in ''|*[!a-zA-Z0-9_-]*) exit 1 ;; esac
field() { loginctl show-session "$session" -p "$1" --value 2>/dev/null || true; }
[ "$(field Seat)" = seat0 ] && [ "$(field Remote)" = no ] &&
    [ "$(field Active)" = yes ] && [ "$(field User)" = "$uid" ] || exit 1
case "$(field Class)" in user|user-early) ;; *) exit 1 ;; esac
kind=$(field Type)
# GNOME can publish its display just after launching the XDG entry.
# A check or a manual resume must never create a new session.
tries=0
if [ "$mode" = start ]; then tries=5; fi
wait_for_display() {
    [ "$tries" -gt 0 ] || exit 1
    tries=$((tries - 1))
    sleep 1
    [ "$(field Active)" = yes ] || exit 1
    [ ! -e /etc/pixovue/maintenance ] && [ ! -e "$base/pixovue-maintenance" ] || exit 1
}
case "$kind" in
    wayland)
        while [ -z "${WAYLAND_DISPLAY:-}" ]; do
            wait_for_display
            WAYLAND_DISPLAY=$(systemctl --user show-environment | sed -n 's/^WAYLAND_DISPLAY=//p')
            export WAYLAND_DISPLAY
        done
        display=$WAYLAND_DISPLAY
        case "$display" in
            "$base"/wayland-*) display=${display#"$base"/} ;;
            wayland-*) ;;
            *) exit 1 ;;
        esac
        case "${display#wayland-}" in ''|*[!0-9]*) exit 1 ;; esac
        while [ ! -S "$base/$display" ]; do wait_for_display; done ;;
    x11)
        case "${DISPLAY:-}" in :[0-9]*) ;; *) exit 1 ;; esac
        case "$DISPLAY" in
            *.*) screen=${DISPLAY#*.}
                case "$screen" in ''|*[!0-9]*) exit 1 ;; esac ;;
        esac
        number=${DISPLAY#:}
        number=${number%%.*}
        case "$number" in ''|*[!0-9]*) exit 1 ;; esac
        while [ ! -S "/tmp/.X11-unix/X$number" ]; do wait_for_display; done ;;
    *) exit 1 ;;
esac
[ "$mode" != check ] || exit 0
if [ "$mode" = start ]; then
    umask 077
    marker=$(mktemp "$base/.pixovue-seat.XXXXXX")
    printf '%s\n' "$session" > "$marker"
    mv -f "$marker" "$base/pixovue-seat"
    XDG_SESSION_TYPE=$kind
    export XDG_SESSION_TYPE
    set -- XDG_SESSION_TYPE
    for variable in DISPLAY WAYLAND_DISPLAY XAUTHORITY; do
        if printenv "$variable" >/dev/null; then set -- "$@" "$variable"; fi
    done
    systemctl --user import-environment "$@"
fi
# Explicitly request the wants as well. Starting an active target on its
# own may leave previously skipped services inactive.
set -- pixovue-display.target pixovue-ui.service pixovue-alert.service
if [ "$mode" = start ]; then
    # Do not keep the GNOME login transaction waiting for Type=notify.
    systemctl --user --no-block start "$@"
else
    systemctl --user start "$@"
fi
