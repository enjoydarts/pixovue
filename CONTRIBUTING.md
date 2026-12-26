# Contributing to Pixovue

Contributions are welcome, including improvements to scene rendering, board support, API adapters, accessibility, documentation and tests.

## Getting started

1. Read the [README](README.md) and [installation and configuration guide](docs/getting-started.md).
2. Create a branch with a focused change. Use the existing firmware and server architecture and include tests when behavior changes.
3. Use synthetic fixtures for development and screenshots. Avoid committing API tokens, Wi-Fi credentials, location histories, customer data, or private deployment and testing notes.
4. Open a pull request describing the change, how it was tested, and any effect on hardware, data providers or configuration.

## Verification

From the repository root:

```sh
make test-pixovue
```

After the firmware dependencies are installed, build and run the settings tests. A complete hardware build check uses the pinned ESP-IDF environment or Docker.

```sh
make test-settings
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001-rgb565
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001-fixture
```

For Worker and RIPE Atlas collector changes, use Node.js 24 or later. The D1 integration tests need local loopback networking.

```sh
cd server
npm ci
npm run typecheck
npx tsc -p ../collector/tsconfig.json
npm test
npm run test:space-weather-d1
node --experimental-strip-types --test ../collector/test/*.test.ts
npm run build
```

GitHub Actions checks the firmware version, manifest and alert audio, runs host, API and collector tests, and builds all three D1001 targets. Test changes against the CI compiler as well as your local toolchain when modifying firmware C++.

## Display and provider changes

- Keep text legible at 1280 × 800 and preserve RGB565 support.
- Label screenshots as rendered fixtures and avoid including actual credentials or personal data. See [screenshot generation](docs/screenshots.md).
- For new data adapters, document the public source, data scope, freshness, attribution, and provider terms in [data sources](docs/data-sources.md). Preserve unknown coverage and separate public notices from account-specific observations.
- For new bundled assets, record the source and applicable license. Keep notices in [docs/licenses](docs/licenses/).

For security-sensitive findings, avoid publishing exploit details, tokens or private data in an issue. Contact the repository maintainer privately.
