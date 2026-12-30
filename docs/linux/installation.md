# Install Pixovue for Linux

Target Ubuntu 26.04 amd64 with a desktop session. Choose an administrator-approved
package and verify its signed manifest before installing it. Local build
artifacts are for development and isolated acceptance testing.

Build from the repository root on Ubuntu:

```sh
sudo apt-get install build-essential cmake ninja-build pkg-config python3 libsystemd-dev \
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

After verifying a signed package on the authorized device, install using
`sudo apt install ./pixovue-linux_0.1.0_amd64.deb`. Add the chosen desktop user
to the `pixovue` group. Set `PIXOVUE_ALLOWED_CLIENT_UID` to that user's numeric
UID and `PIXOVUE_API_ORIGIN` to the HTTPS origin in `/etc/pixovue/pixovue.conf`.
Authorize the user only if they are allowed to view the account's dashboard
data. Log out and log in so the group change applies.

Write the existing Worker device token to `/etc/pixovue/device.token` using a
root-owned editor or secrets provisioning tool. Keep file ownership
`root:root` and mode `0600`. systemd hands the credential to Core. Start or
restart Core after updating its configuration. GNOME's XDG autostart starts
the UI and Alert when the active local `seat0` session logs in. Confirm both
their user units and the Core system unit.

D1001 firmware uses its own [installation instructions](../getting-started.md).
