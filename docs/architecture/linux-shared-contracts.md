# Linux and D1001 shared contracts

The Worker and firmware keep their existing directories and toolchains.
The shared boundary is the API contract, unit semantics and fixture payloads.
Linux implements Qt networking, SQLite, local IPC, rendering and host service
integration. The Worker continues to own authority, provider credentials,
rights decisions and cached responses.

| Contract | Regression evidence |
| --- | --- |
| Weather v1 and v2 | Both client test suites read `tests/fixtures/home-contract/weather-v*.json` |
| Gallery opt-in | Worker parser and Linux tests exercise the eight-provider mask and Masterpieces capability |
| Gallery rights and IO | Linux accepts Worker-selected images, including real dimensions and expiry, and keeps authenticated bytes in memory |
| Journey | Shared fixture exercises whole-day endpoints, three segments and safe shrinkage; Linux rejects gaps that look like points |
| Geometry and UI | Firmware Canvas and Qt Quick remain independent |
| Disaster notifications | Linux validates a byte-identical C++17 EEW state machine against the D1001 host tests. A local TLS source exercises cancellation, subscription recovery and durable deduplication. Live provider acceptance remains open |

No firmware or Worker version bump is coupled to the Linux version.
New Linux-specific features require an API capability or new compatible
route when they would change an existing wire contract.
