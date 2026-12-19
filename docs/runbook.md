# Operations

## Local fixture mode

Use the local migration command in the README. All example data is invented. The scheduler must be exercised with local scheduled events before integrating a real provider.

## Configuration and release

Use separate Cloudflare Workers, D1 and KV resources per environment. The local Wrangler settings use dummy IDs. Configure encrypted secrets outside Git, signed Access JWT issuer/audience and an explicit administrator allowlist. Disable workers.dev and preview URLs when the production network and custom domains are configured. Restrict internal API routes to the service binding and validate JWTs.

Verify provider contracts, data rights and daily usage limits for each enabled integration. Forecast, stock data and billing snapshots have different valid periods and delay semantics. Keep previously fetched values until expiry, and show stale status.

## Production configuration template

The checked-in `apps/api/wrangler.toml` and `apps/admin/wrangler.toml` are local fixture configurations. Create ignored `apps/api/wrangler.production.toml` and `apps/admin/wrangler.production.toml` files from the templates below after production resource IDs exist. Never replace local dummy IDs with production IDs.

`apps/api/wrangler.production.toml`:

```toml
name = "pixovue-api"
main = "src/index.ts"
compatibility_date = "2026-12-18"
workers_dev = false
preview_urls = false
routes = [{pattern = "api.pixovue.com", custom_domain = true}]

[[d1_databases]]
binding = "DB"
database_name = "pixovue-production"
database_id = "<production-d1-id>"
migrations_dir = "../../migrations"

[[kv_namespaces]]
binding = "SNAPSHOTS"
id = "<production-kv-id>"

[vars]
FIXTURE_MODE = "false"
ACCESS_ISSUER = "https://<team>.cloudflareaccess.com"
ACCESS_JWKS_URL = "https://<team>.cloudflareaccess.com/cdn-cgi/access/certs"
ACCESS_AUDIENCE = "<access-application-audience>"
ADMIN_EMAILS = "<administrator-email>"
OPEN_METEO_ENABLED = "false"
```

`apps/admin/wrangler.production.toml`:

```toml
name = "pixovue-admin"
main = ".svelte-kit/cloudflare/_worker.js"
compatibility_date = "2026-12-18"
workers_dev = false
preview_urls = false
routes = [{pattern = "app.pixovue.com", custom_domain = true}]

[[services]]
binding = "API"
service = "pixovue-api"

[vars]
FIXTURE_MODE = "false"

[assets]
directory = ".svelte-kit/cloudflare"
binding = "ASSETS"
```

Fill in the Access settings in the ignored API config. The API requires all four values and a valid matching Access JWT for `/internal/v1/*`. Configure a Cloudflare Access application for `app.pixovue.com` with the matching AUD tag and restrict sign-in to the administrator before deploying the admin Worker. Keep workers.dev and preview URLs disabled for both Workers. The API rejects internal routes on the public API hostname.

Production migrations require a reviewed production database ID. Example commands, run only after verifying that ID and a backup:

```sh
cd apps/api
pnpm exec wrangler deploy --config wrangler.production.toml --dry-run
pnpm exec wrangler d1 migrations apply pixovue-production --remote --config wrangler.production.toml
pnpm exec wrangler deploy --config wrangler.production.toml
cd ../admin
pnpm build
pnpm exec wrangler deploy --config wrangler.production.toml --dry-run
pnpm exec wrangler deploy --config wrangler.production.toml
```

Provider records are seeded disabled by the migrations. Local setup explicitly enables `fixture.*` providers with the command in the README. Production keeps fixture providers disabled. Keep real providers disabled until each source contract, data right, polling interval, and quota is verified.

### Open-Meteo

To expose the optional Open-Meteo controls, set `OPEN_METEO_ENABLED = "true"` in the production API configuration and add `[triggers]` with `crons = ["* * * * *"]`. Deploy after a dry-run. The provider rows stay disabled until the administrator saves a location, confirms the [non-commercial terms of service](https://open-meteo.com/en/terms), and enables them from Providers. Weather uses at least 900 seconds and at most 96 calls/day; outdoor AQI uses at least 1800 seconds and at most 48 calls/day. Only rounded coordinates and the timezone are sent to the fixed [Open-Meteo forecast and AQI APIs](https://open-meteo.com/). The production feed reads the enabled weather rows directly from D1 so disabling a provider or changing the location takes effect immediately. A successful collection also updates the shared KV snapshot.

### Vistink location

Configure the dedicated Vistink location-read bearer as the API Worker's `VISTINK_LOCATION_READ_TOKEN` secret. The adapter calls only `https://api.vistink.com/v1/location`; an optional `VISTINK_LOCATION_URL` must match that endpoint. Enable `vistink-location` in Providers after the credential is provisioned. It polls at least every 900 seconds and uses at most 96 calls per UTC day. Vistink is preferred when the location source is Vistink, a last observation up to 24 hours old can be used as stale, and a configured manual fallback is available afterward. The manual override takes priority. New coordinates invalidate the associated weather rows so the next collection uses the new location. The device feed contains only location quality and weather pages; the bearer and coordinates remain server-side.

### Market and account usage

Enable the providers after confirming your plan and data rights. The adapters use fixed official HTTPS endpoints.

| Provider | Minimum interval | Maximum scheduled runs per UTC day | Source |
| --- | ---: | ---: | --- |
| `eodhd-quotes` | 300s | 288 | [EODHD delayed quotes](https://eodhd.com/financial-apis/live-ohlcv-stocks-api), 8 symbols per request |
| `eodhd-metals` | 3600s | 24 | EODHD daily gold and silver spot closing prices |
| `eodhd-oil` | 21600s | 4 | EODHD/FRED latest daily WTI Cushing spot observation |
| `coingecko` | 300s | 288 | [bitbank](https://github.com/bitbankinc/bitbank-api-docs/blob/master/public-api_JP.md) BTC/ETH JPY exchange quotes or [CoinGecko](https://www.coingecko.com/) aggregate quotes when a demo key is configured |
| `treasury` | 3600s | 24 | [US Treasury daily par yield curve](https://home.treasury.gov/treasury-daily-interest-rate-xml-feed) |
| `cloudflare-d1` | 1800s | 48 | [Cloudflare D1 GraphQL Analytics](https://developers.cloudflare.com/d1/observability/metrics-analytics/), UTC month-to-date account row counts |

Store `EODHD_API_TOKEN`, optional CoinGecko demo key `COINGECKO_API_KEY`, and the dedicated account analytics read credential `CLOUDFLARE_READ_TOKEN` using `wrangler secret put`. Set `CLOUDFLARE_ACCOUNT_ID` in the ignored production configuration. EODHD price data is delayed and an unverified prior close is excluded from change calculations. Daily metals and yield observations display the source's data date/price basis in the management interface and the daily basis on the device. API unit reservations count EODHD symbols and multiple-request providers conservatively. Cloudflare D1 reports row counts, marks incomplete coverage, and does not infer total billing from usage.

Before releasing, run the full test suite, apply migrations in staging, verify the device feed and 24-hour hardware run, and measure D1 row usage and KV writes. Keep the account's quotas under observation. A one-minute pull generates approximately 43,200 GET requests per thirty days per device.

## Rollback

Back up D1 before migrations. Revert to a previously verified Worker deployment and preserve compatibility with the forward-only database schema. Restore the previous Pixovue device script from its backup. Revoke compromised device tokens and rotate credentials outside version control.
