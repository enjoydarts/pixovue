#!/usr/bin/env bash
# Run only in a disposable Ubuntu CI container with no existing installation.
set -euo pipefail
if [[ ! -f /.dockerenv || ${PIXOVUE_DISPOSABLE_CONTAINER:-} != 1 || -e /etc/pixovue ||
      -e /var/lib/pixovue || -e /run/systemd/system ]]; then
    echo 'Refusing to install the test package outside a fresh disposable container' >&2
    exit 2
fi
deb="$1"
dpkg-deb --info "$deb"
dpkg -i "$deb"
test "$(stat -c %a /etc/pixovue/device.token)" = 600
printf 'test-only' > /etc/pixovue/device.token
touch /var/lib/pixovue/db-preserve
dpkg -i "$deb"
test "$(cat /etc/pixovue/device.token)" = test-only
test -e /var/lib/pixovue/db-preserve
desktop-file-validate /etc/xdg/autostart/pixovue-display.desktop
systemd-analyze verify /usr/lib/systemd/system/pixovue-*.service /usr/lib/systemd/system/pixovue-*.timer
XDG_RUNTIME_DIR=$(mktemp -d)
export XDG_RUNTIME_DIR
systemd-analyze --user verify /usr/lib/systemd/user/pixovue-*.service /usr/lib/systemd/user/pixovue-*.target /usr/lib/systemd/user/pixovue-*.timer
/usr/sbin/pixovue-setup --help
/usr/sbin/pixovue-update --help
python3 linux/tests/integration/runtime_smoke.py /usr/bin/pixovue-core /usr/bin/pixovue-ui /usr/bin/pixovue-alert /usr/bin/pixovuectl tests/fixtures/home-contract/weather-v2.json
python3 linux/tests/integration/management.py /usr/bin/pixovue-core /usr/bin/pixovuectl
dpkg -r pixovue-linux
test -e /var/lib/pixovue/db-preserve
test "$(cat /etc/pixovue/device.token)" = test-only

echo "Package installation, local lifecycle and retention checks passed"
