#!/bin/sh
set -eu
# GNOME/XDG autostart can also run for remote sessions. Only attach to the active physical seat.
session=${XDG_SESSION_ID:-}
[ -n "$session" ] || exit 0
seat=$(loginctl show-session "$session" -p Seat --value 2>/dev/null || true)
remote=$(loginctl show-session "$session" -p Remote --value 2>/dev/null || true)
active=$(loginctl show-session "$session" -p Active --value 2>/dev/null || true)
[ "$seat" = seat0 ] && [ "$remote" = no ] && [ "$active" = yes ] || exit 0
systemctl --user start pixovue-display.target
