# V4 verification

This branch is a native Linux preview. The V4 bundle's full acceptance
criteria are still open.

| Area | Verified locally |
| --- | --- |
| Baseline | Clean source at `cebca27fae238d6d8bd65b5124d2a63df5accf85`; host/API/collector CI and three D1001 firmware builds verified |
| Ubuntu build | Ubuntu 26.04 amd64 Docker environment, Qt 6.10, native C++20, CMake and Ninja |
| Linux suite | Eight CTest targets passed, including versioned IPC, weather fixture parity, Gallery and Journey validation, theme, SQLite ledger, release policy and two end-to-end process tests |
| Shared contract | Three Node tests passed against the existing Worker parser/sampler and D1001 weather payloads |
| Isolated HTTPS | Validated TLS to a local fixture Worker, exact v1 Weather fallback, bearer handling, Gallery JPEG, and 401 without fallback |
| Fault injection | Sent a synthetic emergency event during a UI hang, verified the Core and Alert watchdogs, killed the UI and Core, restarted Core and rejected a replayed revision |
| Native screenshots | 28 of 202 states and 47 of 395 reference capture slots. Rendered at 1280×800 and 2560×1600. The weather layout was also inspected at 1280×720 |
| Debian | Built and checked the amd64 package, verified the checksum and ran lintian with no errors. Desktop/systemd unit files passed validation. Ephemeral amd64 install, reinstall and removal preserved the operator credential and state directory |
| D1001 OTA | Root firmware version, firmware files, Worker/collector source and the current D1001 workflow have no changes. Read-only GitHub check returned `v2.17.2` as latest |

The Ubuntu build ran with Linux amd64 binaries. GNU tar in the emulated
archive environment produced an ENOSYS error while creating the Debian data
archive. The final archive was assembled using native Linux tar with the
same installed amd64 binaries. Its installation was verified on amd64.
Lintian still reports advisory warnings for maintainer systemctl calls,
missing man pages and the copyright field format.

The installed systemd units were checked statically. The Docker process
test provides a local systemd-notify socket and validates process
watchdogs and readiness. It does not boot GNOME or systemd as PID 1.

## Coverage still open

- 174 states are outside the implemented Qt coverage. The
  [screen manifest](../../linux/tests/visual/case-manifest.csv) tracks all
  V4 IDs. Run `capture.py --require-complete` to make an incomplete
  manifest a failing verification.
- Live DMDATA ticket and WebSocket reception, EEW/Tsunami snapshot
  reconciliation, space-weather notifications and real audio remain to
  implement and compare with the firmware's complete replay suite.
- The remaining data services, detailed Linux operational/settings panels,
  complete rotation rules, long-duration cache behaviour and complete
  Linux DB migration/rollback testing remain open.
- GitHub publishing/signing and protected Worker deployment workflows
  were added and parsed locally. The live workflow runs, release key
  verification, staging migrations and production deployment were
  outside the authorized execution of this task.
- The physical Quieter 4C installation, seat and audio measurements,
  reboot and power recovery, and 24–72 hour endurance tests are pending.

No fixture credentials or actual emergency events are included in the package.
