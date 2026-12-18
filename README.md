# Pixovue

![Pixovue](assets/logo-dark.svg)

Pixovue is a configurable 52 × 16 pixel dashboard for the Ulanzi TC002 running AWTRIX NG. It combines clock, weather, market, environment and development-cost cards using a Cloudflare Workers API and a SvelteKit management interface.

## Development status

The current build uses synthetic fixtures for local development. Live providers require verified API contracts, credentials, data rights and quota settings before they can be enabled. The device script targets AWTRIX NG for TC002 and needs physical-device qualification. The project does not distribute third-party firmware.

## Start locally

Requirements are Node.js 26.12.1 and pnpm 10.26.0.

```sh
pnpm install --frozen-lockfile
pnpm --filter @pixovue/api exec wrangler d1 migrations apply pixovue-local --local
pnpm --filter @pixovue/api exec wrangler d1 execute pixovue-local --local --command "UPDATE providers SET enabled=1 WHERE id LIKE 'fixture.%'"
pnpm --filter @pixovue/api exec wrangler dev --test-scheduled --ip 127.0.0.1
```

In a second terminal, populate the local fixture snapshot and start the management UI:

```sh
curl 'http://127.0.0.1:8787/__scheduled?cron=*%20*%20*%20*%20*'
pnpm dev:admin
```

The local API uses simulated D1 and KV. The admin UI displays synthetic data when configured for the fixture environment. Never use real API keys in fixture mode.

## Checks

```sh
pnpm lint
pnpm typecheck
pnpm test
pnpm build
pnpm exec playwright install chromium
pnpm test:e2e
```

## Project structure

- `apps/api` — Hono Worker, storage, scheduling and authenticated device feed.
- `apps/admin` — SvelteKit management application.
- `packages/contracts` — shared data validators.
- `packages/domain` — metric normalization and display formatting.
- `device/awtrix-ng` — Berry app and installation guide.
- `device/tools` — host panel model and local script installer.
- `contracts` and `examples` — feed schema and synthetic configuration.
- `migrations` — forward-only D1 migration.

## Device connection

The API accepts a scoped Bearer token on `GET /v1/device/feed`, `GET /v1/device/info` and `POST /v1/device/acks`. A feed contains at most 16 cards, five alerts and 6,144 UTF-8 bytes. The device polls over HTTPS. See [installation and recovery](device/awtrix-ng/README.md).

## Production setup

Deployment is a separate manual step. Create isolated D1, KV, Workers and Cloudflare Access resources with your own resource IDs, configure signed Access JWT verification, and use service bindings for administrative requests. Keep local fixture mode disabled outside local development. Confirm the account's usage limits and data distribution rights before enabling live sources.

AWTRIX NG is distributed separately under the [project's license](https://github.com/Blueforcer/awtrix-ng). Commercial use of its firmware requires the corresponding permission from its rights holder.
