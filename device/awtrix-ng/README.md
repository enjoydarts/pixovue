# TC002 installation and recovery

Pixovue targets the Ulanzi TC002 52 × 16 display with AWTRIX NG. The published 1.3.0 firmware documentation defines the network, script and panel APIs used here. Device-specific behavior must be checked on the installed firmware.

## Install AWTRIX NG

Follow the [official TC002 installation guide](https://blueforcer.github.io/awtrix-ng/tc002/getting-started/tc002/). Use the TC002-specific package and a USB-C data cable. The stock firmware exposes USB briefly after power-on. Preserve the existing firmware recovery path and stable power throughout installation. Installing AWTRIX NG clears the Ulanzi saved Wi-Fi and cloud login.

Use the device's web UI to configure Wi-Fi, time zone and web login. Keep the web UI accessible only on the trusted local network.

## Install Pixovue

1. Register a device in the Pixovue admin UI. Save the displayed scoped token securely.
2. In the AWTRIX NG web UI, install `pixovue.be` as a script named `pixovue`.
3. Set the app's HTTPS URL and API key. The declared secret host must match the HTTPS API host. For another host, update the `hosts=` declaration before installing and enter the token in the native API key settings.
4. Select Pixovue in the app rotation. Set the native clock and brightness to your preference.
5. Verify the initial pull, subsequent refresh, card fit, button and knob controls, and reconnect.

## Pixel layout

The 52 × 16 panel uses a left-hand card label with an enlarged right-hand value. Longer labels can wrap within the label area. When a complete value and label cannot fit horizontally, the display uses a compact label above a large value. Both the physical display and the administration preview use the same 3 × 5 glyph shapes, integer scaling, and fit rules. Status markers and estimated-value indicators are preserved.

## Button, knob and night display

The automatic night schedule shows the clock from the configured start through end time. During
that interval, pressing Select wakes the saved daytime mode for 120 seconds by default. The
`Night display wake duration` setting accepts 30–900 seconds. Pressing Select again extends the
wake period and toggles card rotation; when it expires, the clock returns to the night display, including while card
rotation is paused. Left and Right step through Pixovue cards and also wake the daytime display.
Before the first feed arrives, dial or button steps are queued and applied when cards load.

On the TC002 knob, the first short press wakes the night display. While the daytime cards are
visible, a short press toggles card rotation. Hold the knob to open mode selection, then turn it
to choose a mode; during scheduled night hours this selector offers the four daytime modes.
The physical Select, Left and Right buttons have the same short-press and card-stepping behavior.

Run the input-state regression test with an installed Berry language interpreter:

```sh
node device/tools/test-input.mjs /path/to/berry
```

For a clock with an authenticated local web UI, the host installer can read the script and make a protected backup before replacing it:

```sh
node device/tools/install.mjs http://clock.local
node device/tools/install.mjs http://clock.local --apply
```

Supply the web login in `AWTRIX_AUTH` through your local shell's secure input mechanism. The installer displays the firmware version, updates only the Pixovue app, verifies source readback, and attempts rollback if installation fails. Its default is a read-only dry run.

## Rollback

Use the AWTRIX NG web UI to restore the saved Pixovue source or remove the Pixovue script. Revoke its device token in Pixovue. The native Time and Status apps are retained. If recovery of the original Ulanzi firmware is needed, follow [official reset and recovery](https://blueforcer.github.io/awtrix-ng/tc002/guides/reset-recovery/).

## Qualification checklist

- Verify capabilities, firmware version, 52 × 16 drawing and text fit.
- Test HTTPS certificate verification, scoped token, 60-second polling and background execution.
- Check clock before synchronization, data expiry, offline/reconnect, older feed revisions and mode changes.
- Check button and knob event capture, night wake expiry, pause, native rotation and alerts.
- Run 24 hours and verify reboot/power cut, store persistence, alert deduplication and ACK handling.
- Record available memory and brightness behavior. The TC002 has no ambient light sensor; native brightness remains user-controlled.

Automatic night mode uses the device app settings and native brightness. Visual alerts are currently handled while Pixovue is visible; interrupting another native app and automatic brightness changes require qualification.

The host panel tests exercise feed validation, revision ordering, expiry and acknowledgement state. Physical display, timing, secret storage and firmware lifecycle require device testing.
