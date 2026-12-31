# Install Pixovue for Linux

Target Ubuntu 26.04 amd64 with a desktop session. Choose an administrator-approved
package and verify its signed manifest before installing it. Local build
artifacts are for development and isolated acceptance testing.

Build from the repository root on Ubuntu:

```sh
sudo apt-get install build-essential cmake ninja-build pkg-config python3 libsystemd-dev \
  openssl ca-certificates zlib1g-dev libssl-dev qt6-multimedia-dev qt6-websockets-dev \
  qt6-base-dev qt6-declarative-dev libqt6sql6-sqlite qml6-module-qtquick \
  qml6-module-qtquick-window qml6-module-qtquick-controls qml6-module-qtquick-layouts \
  qml6-module-qtquick-templates qml6-module-qtqml-workerscript fonts-noto-cjk
cmake -S linux -B build/pixovue-linux -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build/pixovue-linux
ctest --test-dir build/pixovue-linux --output-on-failure
DESTDIR="$PWD/build/linux-stage" cmake --install build/pixovue-linux --strip
linux/packaging/scripts/build-deb.sh --root build/linux-stage --version "$(cat linux/VERSION)" \
  --output "build/pixovue-linux_$(cat linux/VERSION)_amd64.deb"
```

On the approved desktop, first [verify the manifest and package](update-and-rollback.md).
Replace the example origin and user with the approved Worker and desktop account.
The token prompt requires a controlling terminal. Use a dedicated Linux token.

For a single owner-authorized display, generate a private 32-byte random value
and encode it as 43 unpadded base64url characters. Give the device this token,
and provision only its lowercase SHA-256 hex digest (over the encoded token
without a newline) as the Worker secret `PIXOVUE_LINUX_OWNER_TOKEN_HASH`.
Use `PIXOVUE_LINUX_OWNER_ENABLED=true` to declare the binding on a live build.
This grants access to ordinary data and private disaster information including
the DMDATA socket endpoint. It does not grant infrastructure administration.
Keep the original device and DMDATA allowlists unchanged. To revoke the display,
remove or replace the secret on the Worker and verify that its old credential
receives HTTP 401. The build flag controls the binding declaration only. An
inherited secret remains active until revoked.

```sh
sudo apt install ./pixovue-linux_0.1.0_amd64.deb
sudo pixovue-setup --user display-user --origin https://worker.example --grant-display-access
sudo systemctl restart pixovue-core.service
```

The setup program records the UID and origin in /etc/pixovue/pixovue.conf.
The token is root-owned with mode 0600. systemd LoadCredential exposes it to Core.
Changing the origin requires --replace-token. If setup fails partway through
an origin change the origin may be blank. Provision it again before restarting.
Log out and log back in to apply supplementary group changes.
The XDG entry validates the physical seat, session and configured UID before
starting the user target. Configure GNOME automatic login separately with
the owner's consent. Remote Login does not designate the physical display.
See [operations](operations.md) and [notification setup](disaster.md).

An optional operator-owned JPEG panorama of up to 12 MiB can be placed at
`$XDG_DATA_HOME/Pixovue/pixovue-ui/panorama.jpg` (normally under
`~/.local/share`). The clock uses a neutral background when none is provided.
Only install artwork you have permission to display.

D1001 firmware uses its own [installation instructions](../getting-started.md).
