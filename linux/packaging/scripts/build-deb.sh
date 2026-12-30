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
for unit in pixovue-user-recovery.timer pixovue-user-recovery.service; do
  install -D -m 0644 "$here/systemd/$unit" "$stage/usr/lib/systemd/user/$unit"
done
mkdir -p "$stage/usr/lib/systemd/user/pixovue-display.target.wants"
for unit in pixovue-ui.service pixovue-alert.service; do
  ln -s "../$unit" "$stage/usr/lib/systemd/user/pixovue-display.target.wants/$unit"
done
install -D -m 0755 "$here/scripts/pixovue-setup" "$stage/usr/sbin/pixovue-setup"
install -D -m 0755 "$here/scripts/pixovue-update" "$stage/usr/sbin/pixovue-update"
install -D -m 0755 "$here/scripts/verify-release.py" "$stage/usr/lib/pixovue/verify-release.py"
doc="$stage/usr/share/doc/pixovue-linux"
install -D -m 0644 "$here/debian/copyright" "$doc/copyright"
release_date=$(LC_ALL=C date -u -d "@$SOURCE_DATE_EPOCH" -R)
printf 'pixovue-linux (%s) unstable; urgency=medium\n\n  * Native Pixovue Linux package.\n\n -- enjoydarts <minoru@kitayama.dev>  %s\n' \
  "$version" "$release_date" | gzip -n -9 > "$doc/changelog.gz"
for program in pixovue-ui pixovue-core pixovue-alert pixovuectl pixovue-setup pixovue-update; do
  section=1
  case "$program" in
    pixovue-core) about="maintain the local dashboard state and notification ledger"
      example="pixovue-core --live"
      note="Runs as a system service. The operator configures the approved Worker origin and device credential with pixovue-setup. Without the live flag the program only accepts fixtures." ;;
    pixovue-ui) about="display the native Pixovue dashboard"
      example="pixovue-ui"
      note="The physical seat starts the full screen Qt application. Left and right change scenes, Space pauses rotation and Escape navigates back." ;;
    pixovue-alert) about="play locally configured Pixovue sounds"
      example="pixovue-alert"
      note="Starts in the active display session. Configure local PCM WAV assets in /etc/pixovue/audio.conf. The test-audio option plays only the dedicated test sound." ;;
    pixovuectl) about="inspect the local Pixovue services"
      example="pixovuectl doctor --json"
      note="Use seismic status or audio status for individual components. The full status snapshot can contain private data. Use diagnostics export FILE to write a redacted report to a new file." ;;
    pixovue-setup) section=8; about="configure a display account and a Worker credential"
      example="pixovue-setup --user DISPLAY_USER --origin HTTPS_ORIGIN"
      note="Requires administrative privileges and a controlling terminal. The credential prompt does not echo the token. Review display group membership before enabling access." ;;
    pixovue-update) section=8; about="verify and apply a signed Pixovue update"
      example="pixovue-update --version VERSION --release DIRECTORY --previous DIRECTORY"
      note="The default check keeps services running. The apply option accepts a planned interruption. Provision a trusted release key and verify the previous package before scheduling maintenance." ;;
  esac
  man="$stage/usr/share/man/man$section"
  mkdir -p "$man"
  {
    printf '.TH "%s" "%s" "%s" "Pixovue Linux"\n' "${program^^}" "$section" "$(LC_ALL=C date -u -d "@$SOURCE_DATE_EPOCH" +%Y-%m-%d)"
    printf '.SH NAME\n%s \\- %s\n.SH SYNOPSIS\n.B %s\n.SH DESCRIPTION\n%s\n' "$program" "$about" "$example" "$note"
    printf '.SH OPTIONS\nRun %s --help for available options.\n' "$program"
  } | sed 's/-/\\-/g;s/\\\\-/\\-/g' | gzip -n -9 > "$man/$program.$section.gz"
done
install -D -m 0644 "$here/debian/control.in" "$stage/DEBIAN/control"
sed -i "s/@VERSION@/$version/g; s/@ARCH@/$arch/g" "$stage/DEBIAN/control"
printf '/etc/pixovue/pixovue.conf\n/etc/xdg/autostart/pixovue-display.desktop\n' > "$stage/DEBIAN/conffiles"
for script in postinst prerm postrm; do install -D -m 0755 "$here/debian/$script" "$stage/DEBIAN/$script"; done
mkdir -p "$(dirname -- "$output")"
dpkg-deb --root-owner-group --uniform-compression --build "$stage" "$output"
dpkg-deb --info "$output" >/dev/null
