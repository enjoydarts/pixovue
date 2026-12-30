# Operate Pixovue for Linux

Use the SSH alias appropriate to the device. These commands are for the
authorized Ubuntu device or an isolated lab environment.

```sh
systemctl status pixovue-core.service pixovue-recovery.timer
systemctl --user status pixovue-display.target pixovue-ui.service pixovue-alert.service
pixovuectl status --json
journalctl -u pixovue-core.service -n 50
journalctl --user -u pixovue-ui.service -u pixovue-alert.service -n 50
```

The local status response contains display data that can include private
location context. Review it before including it in a diagnostic export.
Core logs do not include the device credential.

| Symptom | Check |
| --- | --- |
| UI fails or freezes | Restart the user UI unit. Core and Alert have independent lifecycles |
| Network unavailable | Check the clock, network and configured HTTPS origin. Core retries within its own schedule |
| Authentication rejected | Check the authorized token with the operator, then restart Core after reprovisioning |
| Core fails repeatedly | Check its SQLite and credential configuration. The recovery timer uses a cooldown |
| No graphical display after remotely logging in | Check `loginctl` and re-establish the active physical session. Core can run without a local login |

Set the root-owned `/etc/pixovue/maintenance` marker before a planned Core
stop. Remove it when the supervised device can resume operation. Use
`systemctl --user stop pixovue-display.target` for a display-only stop.
Removing the package keeps operator data and credentials for deliberate cleanup.

Deploy and test independently of GNOME Remote Login, unattended OS updates,
BIOS power recovery and the network management stack. Confirm physical seat,
real display resolution, suspend/power behaviour and sound-device readiness
during acceptance.
