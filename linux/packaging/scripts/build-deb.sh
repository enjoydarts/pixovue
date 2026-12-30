#!/usr/bin/env bash
set -euo pipefail
usage() { echo "usage: $0 --root <cmake-install-root> --version <x.y.z> --output <file.deb> [--arch amd64|arm64]" >&2; exit 2; }
root= version= output= arch=amd64
while (($#)); do
  case "$1" in
    --root) root=${2:?}; shift 2 ;;
    --version) version=${2:?}; shift 2 ;;
    --output) output=${2:?}; shift 2 ;;
    --arch) arch=${2:?}; shift 2 ;;
    *) usage ;;
  esac
done
[[ -d "$root" && -n "$output" && "$version" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]] || usage
[[ "$arch" == amd64 || "$arch" == arm64 ]] || usage
command -v dpkg-deb >/dev/null || { echo 'dpkg-deb is required' >&2; exit 1; }
for bin in pixovue-core pixovue-ui pixovue-alert pixovuectl; do [[ -x "$root/usr/bin/$bin" ]] || { echo "missing installed binary: $bin" >&2; exit 1; }; done
here=$(cd -- "$(dirname -- "$0")/.." && pwd)
if [[ -z "${SOURCE_DATE_EPOCH:-}" ]]; then
  SOURCE_DATE_EPOCH=$(git -C "$here" log -1 --format=%ct)
fi
[[ "$SOURCE_DATE_EPOCH" =~ ^[0-9]+$ ]] || { echo 'invalid SOURCE_DATE_EPOCH' >&2; exit 2; }
export SOURCE_DATE_EPOCH
stage=$(mktemp -d); trap 'rm -rf "$stage"' EXIT
cp -a "$root/." "$stage/"
install -D -m 0644 "$here/systemd/pixovue-core.service" "$stage/usr/lib/systemd/system/pixovue-core.service"
install -D -m 0644 "$here/systemd/pixovue-display.target" "$stage/usr/lib/systemd/user/pixovue-display.target"
install -D -m 0644 "$here/systemd/pixovue-ui.service" "$stage/usr/lib/systemd/user/pixovue-ui.service"
install -D -m 0644 "$here/systemd/pixovue-alert.service" "$stage/usr/lib/systemd/user/pixovue-alert.service"
install -D -m 0644 "$here/systemd/pixovue-recovery.service" "$stage/usr/lib/systemd/system/pixovue-recovery.service"
install -D -m 0644 "$here/systemd/pixovue-recovery.timer" "$stage/usr/lib/systemd/system/pixovue-recovery.timer"
install -D -m 0755 "$here/scripts/recover-services.sh" "$stage/usr/lib/pixovue/recover-services.sh"
install -D -m 0755 "$here/scripts/seat0-autostart.sh" "$stage/usr/lib/pixovue/seat0-autostart.sh"
install -D -m 0644 "$here/autostart/pixovue-display.desktop" "$stage/etc/xdg/autostart/pixovue-display.desktop"
install -D -m 0644 "$here/pixovue.conf" "$stage/etc/pixovue/pixovue.conf"
doc="$stage/usr/share/doc/pixovue-linux"
install -D -m 0644 "$here/debian/copyright" "$doc/copyright"
release_date=$(LC_ALL=C date -u -d "@$SOURCE_DATE_EPOCH" -R)
printf 'pixovue-linux (%s) unstable; urgency=medium\n\n  * Native Pixovue Linux package.\n\n -- enjoydarts <minoru@kitayama.dev>  %s\n' \
  "$version" "$release_date" | gzip -n -9 > "$doc/changelog.gz"
install -D -m 0644 "$here/debian/control.in" "$stage/DEBIAN/control"
sed -i "s/@VERSION@/$version/g; s/@ARCH@/$arch/g" "$stage/DEBIAN/control"
printf '/etc/pixovue/pixovue.conf\n/etc/xdg/autostart/pixovue-display.desktop\n' > "$stage/DEBIAN/conffiles"
for script in postinst prerm postrm; do install -D -m 0755 "$here/debian/$script" "$stage/DEBIAN/$script"; done
mkdir -p "$(dirname -- "$output")"
dpkg-deb --root-owner-group --uniform-compression --build "$stage" "$output"
dpkg-deb --info "$output" >/dev/null
