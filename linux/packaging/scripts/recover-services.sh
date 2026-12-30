#!/bin/sh
set -eu
[ ! -e /etc/pixovue/maintenance ] || exit 0
systemctl is-failed --quiet pixovue-core.service || exit 0

# Restart at most once in each 15-minute recovery window. Normal Restart=
# attempts are tracked separately by the service's start limit.
read -r uptime _ < /proc/uptime
now=${uptime%%.*}
last=0
stamp=/run/pixovue-recovery/last
if [ -r "$stamp" ]; then
    read -r last < "$stamp"
fi
case "$last" in *[!0-9]*|'') last=0 ;; esac
if [ "$last" -gt 0 ] && [ "$((now - last))" -lt 900 ]; then
    exit 0
fi
printf '%s\n' "$now" > "$stamp.tmp"
mv "$stamp.tmp" "$stamp"
systemctl reset-failed pixovue-core.service
systemctl start pixovue-core.service
