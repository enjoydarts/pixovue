# Linux architecture

The Linux client uses C++20 and Qt 6.4 or newer. Ubuntu 26.04 uses Qt 6.10 in
the build tested here. Core owns configuration, connection scheduling, Linux
clock trust and SQLite. The Qt Quick UI and Alert are separate graphical-user
processes with their own systemd watchdogs. The CLI queries Core over the same
local socket.

| Process | Interface |
| --- | --- |
| Core | System unit, HTTPS to the configured Worker, SQLite, Unix socket `/run/pixovue/core.sock` |
| UI | User unit on the active physical seat, Qt Quick window and local display preferences |
| Alert | User unit with prioritized PCM playback, local output probe and notification acknowledgements |
| CLI | `pixovuectl status --json` and `pixovuectl fixture replay FILE` |

IPC v1 uses a four-byte big-endian length followed by a bounded JSON object
(maximum 1 MiB). The application user and explicitly configured display UID
are authenticated with Linux peer credentials. Hello identifies the negotiated
version and client role. Core returns a snapshot with generation and revision.
A restarted Core uses a new generation. An IPC client requests a fresh snapshot
when a revision gap occurs. Socket mode, group membership and peer UID all apply.
Only the UI role selects scenes. Only a fixture-mode Core accepts a replay.

Weather, Gallery and Journey use the existing authenticated Worker routes. The
Weather client attempts v1 only on the documented v2 `404 not_found`. Requests
use TLS validation, total and idle deadlines, a single in-flight request and
bounded retry. A Worker rejection stops further requests until an administrator
corrects the credentials and restarts Core. Gallery and Journey assets are
fetched from the configured Worker on the Core side. Asset bytes and location
data remain in process memory and expiry removes them from view. Live authorized
weather from a prior boot is fetched again. An unconfigured or expired model has
an explicit unavailable state.

A fixture Core keeps its notification ledger in a separate SQLite file with
WAL and FULL synchronization. It persists event revisions, cancellation and
notification states before dispatch. A fresh synthetic event can reach an
explicitly enabled simulated sink in the Alert process. SQLite restart
reconciliation changes outstanding sent/started entries to uncertain. A late,
duplicate or cancelled revision cannot replay a historical notification.
Live mode validates a separate Worker-issued WebSocket ticket, uses distinct
storage for recovered warnings, and accepts no fixture replay. See the
[disaster protocol and audio policy](disaster.md). A simulated acknowledgement
measures process delivery only.

Worker response models are documented in the [scene matrix](scene-matrix.md).
Jobs for solar switching, weather warnings and space weather alerts have
independent schedules. Rotation signals keep a bounded portion of recent
public measurements until expiry. The visual layer uses a 1600 logical
pixel canvas with a height between 900 and 1000. Native compositing uses
Qt Quick and per-family presentations. Local artwork library records store IDs.
The preview photographs and artworks reside in the test tree.


[Qt Quick deployment and resources](https://doc.qt.io/qt-6/qtquick-deployment.html) ·
[systemd credentials](https://www.freedesktop.org/software/systemd/man/latest/systemd.exec.html)
