# Pixovue RIPE Atlas collector

This service consumes the public RIPE Atlas result stream and publishes bounded, per-country and address-family aggregates to the Pixovue Worker. Raw result rows are processed in memory and are never written to disk or included in logs. The persistent volume stores the selected public probe cohort, per-root aggregates, baseline state, and aggregate delivery outbox.

## Coolify deployment

Create a Docker Compose application from this repository using the root-level `compose.atlas.yaml`. Set the Coolify domain to route HTTPS traffic to the service on container port `8080`; the Compose file exposes that port to the Coolify proxy and does not publish a host port. The only public route is `GET /healthz`, which returns a minimal readiness status. Keep the named volume `atlas-collector-data` attached across deploys.

Configure these environment variables in Coolify's secret/environment settings:

| Variable | Purpose |
| --- | --- |
| `PIXOVUE_WORKER_URL` | HTTPS base URL of the Pixovue Worker API. |
| `ATLAS_STREAM_INGEST_TOKEN` | Random bearer token shared with the Worker ingest endpoint. Store the corresponding SHA-256 hash in the Worker secret configuration. |
| `ATLAS_USAGE_CONFIRMED` | Set to `true` after reviewing RIPE Atlas acceptable use. |
| `ATLAS_PERSONAL_NONCOMMERCIAL` | Set to `true` to confirm personal, non-commercial use. |

The container requires Node.js 24 or later and uses the built-in WebSocket and SQLite APIs. It reconnects to the anonymous public stream, requires exact acknowledgements for the six reviewed measurements, and marks windows incomplete after reconnects or upstream drops. It selects a bounded public cohort from RIPE metadata and refreshes it daily.

Logs contain service events and aggregate counts only. Do not enable request-body logging or add raw stream logging. Do not publish the SQLite volume or copy it into public artifacts.

## Local synthetic checks

From the repository root, run `node --experimental-strip-types --test collector/test/*.test.ts`. Tests use synthetic data and temporary SQLite files. A local container can be built with `docker compose -f compose.atlas.yaml build`; running it requires the four configuration variables above.
