#!/bin/sh
set -eu
[ ! -e /etc/pixovue/maintenance ] || exit 0
scope=${1:-system}
case "$scope" in
    user)
        base=${XDG_RUNTIME_DIR:?}
        [ ! -e "$base/pixovue-maintenance" ] || exit 0
        systemctl --user is-active --quiet pixovue-display.target || exit 0
        /usr/lib/pixovue/seat0-autostart.sh check || exit 0
        units="pixovue-ui.service pixovue-alert.service"
        set -- --user
        ;;
    system)
        base=/run/pixovue-recovery
        units=pixovue-core.service
        set --
        ;;
    *) exit 2 ;;
esac
read -r uptime _ < /proc/uptime
now=${uptime%%.*}
for unit in $units; do
    systemctl "$@" is-failed --quiet "$unit" || continue
    systemctl "$@" is-enabled --quiet "$unit" || continue
    stamp="$base/last-$unit"
    last=0
    if [ -r "$stamp" ]; then read -r last < "$stamp" || last=0; fi
    case "$last" in *[!0-9]*|'') last=0 ;; esac
    if [ "$last" -gt 0 ] && [ "$((now-last))" -lt 900 ]; then continue; fi
    printf '%s\n' "$now" > "$stamp.tmp"
    mv "$stamp.tmp" "$stamp"
    echo "pixovue-recovery unit=$unit retry=1 next_allowed_uptime=$((now+900))"
    systemctl "$@" reset-failed "$unit"
    systemctl "$@" start "$unit"
done
