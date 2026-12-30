# Linux V5 implementation baseline

The V5 implementation continues the V4 worktree at `3d3b186b9fb2660c11ef4575647c5f50b8d3e128`.
The implementation starts at the newer `origin/main` commit
`cebca27fae238d6d8bd65b5124d2a63df5accf85`, D1001 `v2.17.2`. That commit
includes the device Gallery settings entry, Masterpieces delivery interoperability,
and the larger D1001 artwork layout. The original local checkout contains other
in-progress changes. V5 uses the separate `feature/linux-monorepo-v4` worktree.

| Baseline | Result |
| --- | --- |
| D1001 host | `make test-pixovue test-settings` passed in the clean baseline |
| Worker | TypeScript, 461 unit tests, 6 D1 integration tests and fixture build passed |
| Collector | TypeScript and 4 unit tests passed |
| Published build at the same SHA | Host, API, version, RGB888, RGB565, fixture, and release jobs passed |
| Firmware paths and OTA | Root `VERSION`, existing build targets, release asset names and the D1001 workflow are preserved |

[Baseline GitHub Actions run](https://github.com/enjoydarts/pixovue/actions/runs/52724026635)

The bundle includes 202 screen descriptions and 395 render references. Its
Theme acceptance table references the previous inventory count in one row. Use
202/395 as the V5 verification denominator. The source screenshots contain
synthetic data and serve as comparison references. The native client renders
from QML and view models.
