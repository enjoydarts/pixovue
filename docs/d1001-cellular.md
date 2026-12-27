# D1001 cellular and GNSS commissioning

The optional EC21-J build is for local commissioning on the reTerminal D1001 V1.0. Wi-Fi only and GNSS off are the defaults, including after a settings migration. The board, modem interfaces, SIM, routing and long-running behavior still need hardware verification. Keep a Wi-Fi recovery image before starting.

## Build and recover

Build the Wi-Fi recovery image first, then the cellular diagnostic image. Keep their manifests and flash arguments with the respective binaries.

```sh
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
PIXOVUE_CELLULAR=1 PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

The output directories are `build/PixovueD1001/` and `build/PixovueD1001Cellular/`. The second build supports enumeration and AT diagnostics without permitting PPP dial. After the operator reviews and explicitly approves the exact board, descriptor, modem firmware and antenna setup, run `MODEM STATUS` after `MODEM PROBE` and record the reported profile fingerprint. A reviewed build requires that exact nonzero fingerprint as 16 hexadecimal digits as well as the dial approval flag.

```sh
printf 'Verified EC21-J profile fingerprint (16 hex digits) '
read -r ec21j_profile_fingerprint
PIXOVUE_CELLULAR=1 PIXOVUE_EC21J_DIAL_APPROVED=1 \
  PIXOVUE_EC21J_PROFILE_FINGERPRINT="$ec21j_profile_fingerprint" \
  PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

The reviewed artifact is in `build/PixovueD1001CellularReviewed/`. Review the hardware identity and the new fingerprint after changing the module or its firmware. Hardware compatibility and radio approval require a separate operator check.

To back up settings without credentials, start with [the public settings template](../examples/defaults.json) and record the nonsecret preferences you need to restore, including rotation, display options, link mode, GNSS mode and data limits. Keep private network and API values in the existing device store. A full flash or raw NVS dump can contain credentials and is unsuitable for sharing. Restore those preferences in Settings. The USB `SETTINGS <json>` command accepts up to 2,048 bytes including the command prefix and requires Settings to be open. A compact JSON record must include `schemaVersion`, `locale`, `timeZone`, `theme`, `motion`, `brightnessPct`, `transitionMs`, `resumeAfterSec`, `rotation`, `night`, `chime` and `privacy`. Omitted optional groups take their defaults. The full example exceeds the serial limit even when compacted.

For recovery, send `LTE STOP` and `GNSS STOP`, save Wi-Fi only and GNSS off, then restart. Send `MODEM STOP` to cancel a standalone diagnostic. The modem idles before powering down when no active connection or fix requires it. If the device is unresponsive or the network will not recover, use the Wi-Fi image and follow the generated flash arguments and the USB recovery steps for the device's OTA layout. Preserve NVS and verify Wi-Fi, USB and time after boot. [Pixovue USB recovery and OTA layout](getting-started.md#identify-and-roll-back-a-release)

## Board and modem

Verify the board revision before applying power. Disconnect USB power and the battery before handling the Mini PCIe card or its antenna cables. Secure the card and check the cover and cable routing. Verify the antenna and modem combination before RF testing. The EC21-J uses MAIN and DIV for LTE and a separate GNSS port on GNSS-capable variants. Use antennas approved for the exact combination and check active GNSS antenna bias compatibility. Powering the modem can cause network registration, even when no PPP session is requested. [Seeed D1001 hardware documents](https://wiki.seeedstudio.com/getting_started_with_reterminal_d1001/#resources) · [SORACOM EC21-J with GNSS](https://www.soracom.jp/store/5295/) · [Quectel EC21 Mini PCIe hardware guide](https://www.quectel.com/content/uploads/2024/02/Quectel_EC21_Series_Mini_PCIe_Hardware_Design_V1.5-4.pdf)

| D1001 signal | V1.0 connection | Commissioning use |
| --- | --- | --- |
| `PCIE_USB_DN` and `PCIE_USB_DP` | U21 pins 36 and 38 to ESP32-P4 USB HS | The modem enumerates on the internal USB bus. USB-C Serial/JTAG is separate. |
| `PCIE_UART_RX` and `PCIE_UART_TX` | Unconnected on the top sheet | AT commands use USB. |
| `BSP_LTE_PWR_EN` | PCA9535 bit 15, PCIe 3.3 V enable | The firmware starts with the rail disabled. |
| `BSP_LTE_AIRPLANE_MODE` | PCA9535 bit 13 | Logical levels require confirmation on the physical board. |
| `BSP_LTE_RESET` | PCA9535 bit 14 | Verify the reset line on the actual revision. |
| `BSP_LTE_DTR` | PCA9535 bit 4 | Separate from the USB modem control transfers. |
| `BSP_LTE_WAKE_HOST` | ESP32-P4 GPIO 2 | Wake signal defined by the BSP. |
| `ANT2` and `J9` | U.FL to SMA board feedthrough | Verify the connector polarity and route a suitable coax cable for this feedthrough. |

Confirm signal routing against the board revision. The pin names and expander bit numbers come from the pinned BSP. [Seeed V1.0 schematic](https://files.seeedstudio.com/wiki/reTerminal_d10xx/res/reTerminal_D1001_260715.pdf) · [Pinned BSP revision](../firmware/d1001.lock.json)

The driver treats Quectel VID `2c7c`, PID `0121`, configuration 1 with independent vendor bulk interfaces 2 and 3 as an EC21 candidate. Interface 2 is the AT candidate, and interface 3 is the PPP candidate. Check both against the enumerated descriptors and the reported modem model and firmware before approving dial. The firmware uses the ESP-IDF USB Host and lwIP PPP interfaces. [Quectel USB interface guide, table 2](https://www.quectel.com/content/uploads/2024/02/Quectel_WCDMALTE_Linux_USB_Driver_User_Guide_V1.8-4.pdf) · [ESP-IDF 5.4.2 P4 USB Host](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32p4/api-reference/peripherals/usb_host.html) · [ESP-IDF 5.4.2 ESP-NETIF](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32p4/api-reference/network/esp_netif_programming.html)

## Settings, limits and USB commands

For normal use, install the reviewed non-trial build, open **Settings → 通信 → 回線モード**, select **自動** (Automatic), and choose **保存** (Save). The selection is kept across restarts. Confirm the APN, roaming permission, monthly limit and that **LTE 一時停止** is off before saving. Roaming starts disabled. The Excite Fit preset selects `vmobile.jp` and leaves credentials unset. For another approved APN, open Settings, send `LTEAPN <apn>` over USB and save the draft. Use PAP or CHAP per the carrier's current instructions. [BB.excite Mobile APN settings](https://bb.excite.co.jp/exmb/sim/apn/)

Automatic mode gives saved Wi-Fi networks up to 20 seconds at startup. If the first join has no IP after 10 seconds, the station tries the next saved entry. Later link losses have a five-second recovery window. It validates Wi-Fi through the Wi-Fi route before returning from LTE. The intended return gate is two successes at least 15 seconds apart and at least 60 seconds on LTE. A service-specific failure alone does not trigger a route change. Forced modes restrict route selection to the chosen link. LTE is for configured external HTTPS traffic and approved data. OTA and Journey map PNGs require Wi-Fi. During switching, an old response must not overwrite the current snapshot. Disaster WebSocket recovery is checked separately from ordinary polling.

During scheduled night mode, Automatic holds off starting a new LTE connection while the device clock is trusted, including after Wi-Fi loss. A connection already starting or using PPP can continue. With an untrusted clock, the usual LTE gates apply.

With a configured LTE connection and Gallery enabled, the normal and warning usage tiers allow Gallery metadata, artwork details and the current artwork JPEG to start only while Gallery is on screen, including its initial loading screen. Wi-Fi can still prefetch the next artwork. LTE skips next-artwork prefetch. Leaving Gallery does not by itself interrupt an ongoing download. Failed Gallery requests wait at least 60 seconds before another LTE attempt. The essential-only and stopped tiers block new Gallery requests over LTE. Cached works can still display. [Gallery operation](gallery.md#device-settings-and-operation)

Automatic fallback can incur carrier charges. The optional Fit target warns at 2.0 GB, limits LTE to disaster, time and connection traffic at 2.5 GB, and stops PPP at 2.8 GB. The thresholds use decimal gigabytes and apply to this device. A custom monthly limit can stop LTE sooner. **When LTE stops, disaster reception over LTE stops too.** The estimate counts bytes at the device's PPP transport, including framing seen at that layer. Check the carrier portal for the billed total. The firmware checkpoints usage and uses the trusted JST month for resets. [BB.excite Mobile Fit plan](https://bb.excite.co.jp/exmb/sim/fit/)

Open **位置情報** to save On Demand or Periodic mode. Periodic mode requests a local fix every 15 minutes in normal conditions. A one-shot fix uses the dedicated AT interface, runs for up to 180 seconds and can run independently of PPP. If a suitable independent AT interface is unavailable during PPP, defer the fix. Position is shown only in the explicit local details view. No forecast or Journey location is replaced. [Quectel LTE GNSS application note](https://forums.quectel.com/uploads/short-url/zjzsqfCXEVzM5utCpHYw5sQ3OVG.pdf)

Use a USB serial terminal at 115200 baud. Send one line at a time and wait for its result. Start with passive status. Check the antenna and power setup before requesting enumeration or probing. Keep the device Settings open for credential changes. Use a terminal with local echo and session logging disabled for credential input.

| Command | Expected behavior | Check next on failure |
| --- | --- | --- |
| `LTE CONFIG` | Reports `stored` from the active NVS slot, `selected` from the application's current settings, and `effective` from the link task. | `stored=unknown` means the active slot could not be read or validated. `effective=auto` reports the policy mode. Use `MODEM STATUS` and `LINK LOG` for the active route and connection state. |
| `MODEM STATUS` | Reads the current state without powering the modem and reports the exact profile fingerprint after a successful probe. | Check the build, requested mode and feature gate. |
| `MODEM ENUMERATE` | Powers the module and collects descriptors without requesting PPP. | Check power rail, USB Host and descriptor completeness. |
| `MODEM PROBE` | Includes enumeration and identifies the candidate AT interface and firmware. | Review descriptors and bounded AT timeout. |
| `MODEM SIM` | Reads SIM state, registration and signal without requesting PPP. | Check insertion, PIN requirement, registration and coverage. |
| `MODEM STOP` | Cancels standalone enumeration, probe or SIM diagnostics. Active PPP and GNSS continue. | Check the pending diagnostic and final state. |
| `GNSS ONCE` | Requests one local fix with saved On Demand or Periodic mode. | Check antenna, AT availability, acquisition time and support. |
| `GNSS STOP` | Stops the current fix and clears the local result. | Check pending AT work and the saved mode. |
| `LTE TEST CONFIRM` | Requests one reviewed, operator-confirmed connection test. | Review the detected profile, APN, budget, roaming, PDP, authentication and PPP state. |
| `LTE SWITCH CONFIRM` | On the reviewed manual trial only, disconnects this station for a single authorized automatic failover. Paid traffic and a temporary alert gap are possible. | [Gates and recovery checks](d1001-ec21j-start.ja.md#端末単体の切替試験). |
| `LTE STOP` | Stops PPP and suppresses automatic LTE start. | Check the current route and disaster reception. |
| `LTE RESUME` | Releases the manual pause subject to the saved mode and usage gate. | Check the cost, hardware and eligibility gates. |
| `LINK LOG` | Prints the bounded route and transition log. | Check the first failed stage and elapsed time. |
| `LTEAPN <apn>` | Updates only the draft custom APN and selects Custom. Save in Settings to apply it. | Check the Settings gate and APN format. |
| `LTEAUTH {"method":"pap"}` | Selects PAP with username and password unset. `chap` also works. | Check the Settings gate and input format. |
| `LTEAUTH CLEAR` | Removes stored PPP authentication values. | Check the Settings gate and storage result. |

`LTE AUTO CONFIRM` is a local setup command for an operator-authorized reviewed non-trial build compiled with `PIXOVUE_EC21J_SETUP_BOOT` set to one designated boot sequence. It can succeed once during that boot and saves only the link mode. It requires a verified boot with no OTA in progress, closed Settings, trusted time, a ready saved Wi-Fi connection and healthy disaster reception without an active alert. Keep Wi-Fi only, Excite Fit, roaming off and LTE unpaused in the saved settings. Run `MODEM SIM`, confirm the approved profile, ready SIM and home registration, and wait for the modem to power off with no dial recorded. If the command returns `OK LTE AUTO`, check `LTE CONFIG` for `stored=auto`. Wi-Fi can remain the active route until fallback is needed. A normal build omits the setup command.

For drivers that require values, the local `LTEAUTH` input accepts optional `username` and `password` fields. Omission or JSON `null` leaves a field unset. An empty string supplies a blank field. The settings JSON export format contains no authentication values. Keep serial diagnostic records free of credentials, SIM or modem identifiers, coordinates and raw NMEA. Record only permitted descriptors, stage names and timings.

## Hardware record sheet

Copy this blank sheet for each assembly. Record the hardware revision, firmware manifest, permitted USB descriptors, start and finish times, and sanitized observations in a private test record. Inject failures through software or isolated fixtures. Keep the card and antenna connections in place while powered.

| ID | Test | Record | Status |
| --- | --- | --- | --- |
| H01 | Boot existing settings with no modem | Wi-Fi, touch, display, USB and time. Count resets. | Untested |
| H02 | Enumerate and probe with the approved hardware assembly | USB descriptors, AT and firmware, USB-C coexistence and 3.3 V rail. | Untested |
| H03 | Cold-boot LTE only with no saved SSID | PPP IP, DNS, time and fresh results from both API families. | Untested |
| H04 | Lose and restore the access point | Transfer timings, last success and PPP starts and stops. Watch LTE byte growth stop. | Untested |
| H05 | Test upstream loss, DNS failure, captive portal and a single service failure | Expected fallback, no credential disclosure to the portal and no route loop. | Untested |
| H06 | Use intermittent Wi-Fi with different DNS on each link | Verify Wi-Fi probes use Wi-Fi and old replies cannot publish. | Untested |
| H07 | Test missing SIM, PIN, bad APN, no coverage and exhausted budget | Distinct failures, usable settings and clock, bounded dial attempts. | Untested |
| H08 | Run a one-shot fix outdoors and a timeout indoors | First fix time, satellites, HDOP and bounded exit after no fix. | Untested |
| H09 | Request GNSS during PPP traffic and Wi-Fi return | Independent AT and data, GNSS through PPP stop, zero PPP starts for GNSS alone. | Untested |
| H10 | Inject USB disconnect, re-enumeration and cancellation | Safe cleanup, no duplicate owners or stale PPP, USB recovery. | Untested |
| H11 | Repeat 20 route switches at full brightness and run up to 24 hours | Resets, brownouts, heap and DMA trends, display behavior and usage. | Untested |
| H12 | Save Wi-Fi only and GNSS off, then restart | Zero LTE dials, modem power state and settings retention. | Untested |
| H13 | Inject disaster updates, corrections, cancellations and tsunami clear during switching | Recovery times, notification count and no replay or state regression. | Untested |
| H14 | Switch Gallery from Wi-Fi to LTE with Smart Rotation running and exercise the usage tiers | Foreground catalog, details and current JPEG in normal and warning tiers, including initial loading. No new request after leaving Gallery and no LTE next-artwork prefetch. A request already started can finish after leaving. At least 60 seconds between an LTE failure and the next attempt. No new Gallery request in essential-only or stopped LTE, cached work still visible, responsive touch and disaster traffic. | Untested |
| H15 | Inject queue saturation, USB disconnect and late PPP IP notification | No stale pointer access, double dial or reconnect after stop. | Untested |
| H16 | Simulate Fit thresholds and a JST month boundary | Warning and restricted mode, stop banner, reboot retention and one trusted-month reset. | Untested |
