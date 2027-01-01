# Operate Pixovue for Linux

Use the SSH alias appropriate to the device. These commands are for the
authorized Ubuntu device or an isolated lab environment.

```sh
systemctl status pixovue-core.service pixovue-recovery.timer
systemctl --user status pixovue-display.target pixovue-ui.service pixovue-alert.service
pixovuectl doctor --json
pixovuectl seismic status --json
pixovuectl audio status --json
pixovuectl maintenance status
pixovuectl diagnostics export "$HOME/pixovue-diagnostic-$(date +%s).json"
journalctl -u pixovue-core.service -n 50
journalctl --user -u pixovue-ui.service -u pixovue-alert.service -n 50
```

The export uses a field allowlist and creates a new mode-0600 file. The full
local status snapshot from pixovuectl status --json can contain private data.
Keep that snapshot on the device. Doctor reports the service manager state
and the Core view of UI and Alert connectivity. If the socket cannot be
reached, use systemctl and the journal directly.

## Display controls

Click the dashboard body or press **Enter** to open the main detail view
where available. On the clock this opens weather, then the forecast.
Use **Esc** to return. **Up/Down** and **Tab/Shift+Tab** move focus
between controls. **Enter** activates the focused button. **Left/Right**
switch scenes. **Space** pauses or resumes rotation when no button has focus.

The pointer hides after five seconds of inactivity in the active window.
Moving the pointer, clicking, scrolling, touching the screen or pressing a
key restores it. The first input also performs its usual action.

Press **S** on a scene to open Settings. Use the arrow keys to move
between categories, rows, and controls. Press **Enter** to activate the
focused control or start editing. Press **Esc** to cancel an edit or go
back. Leaving Settings with unsaved changes opens a confirmation. Choose
whether to keep editing or discard the changes. To apply edits, focus
**変更を保存** (Save changes), press **Enter**, and wait for the saved
message.

Core fetches most scene feeds for the selected scene. A missing model for
a scene that is off screen is expected. Leaving a private scene clears its
model. An early revisit may show a waiting message while Core observes the
60-second minimum for replacing an eligible model. Existing retry and
rate-limit deadlines still apply. Traffic keeps its own scheduled fetch
time.

## Maintenance and recovery

Run pixovuectl maintenance on to stop the desktop and audio together.
Resume them with pixovuectl maintenance off in the authorized physical session.
The user timer checks failed units every five minutes and the Core timer runs
each minute. After a failed unit reaches its start limit the fallback timer
allows one attempt per unit per 15 minutes. A manual stop leaves a service
inactive. Recovery only retries failed units. For a persistent disable, mask
the appropriate user unit and confirm the operator understands the effect on
audio or display.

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
