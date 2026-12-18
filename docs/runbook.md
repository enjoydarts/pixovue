# Operations

## Local fixture mode

Use the local migration command in the README. All example data is invented. The scheduler must be exercised with local scheduled events before integrating a real provider.

## Configuration and release

Use separate Cloudflare Workers, D1 and KV resources per environment. The local Wrangler settings use dummy IDs. Configure encrypted secrets outside Git, signed Access JWT issuer/audience and an explicit administrator allowlist. Disable workers.dev and preview URLs when the production network and custom domains are configured. Restrict internal API routes to the service binding and validate JWTs.

Verify provider contracts, data rights and daily usage limits for each enabled integration. Forecast, stock data and billing snapshots have different valid periods and delay semantics. Keep previously fetched values until expiry, and show stale status.

Before releasing, run the full test suite, apply migrations in staging, verify the device feed and 24-hour hardware run, and measure D1 row usage and KV writes. Keep the account's quotas under observation. A one-minute pull generates approximately 43,200 GET requests per thirty days per device.

## Rollback

Back up D1 before migrations. Revert to a previously verified Worker deployment and preserve compatibility with the forward-only database schema. Restore the previous Pixovue device script from its backup. Revoke compromised device tokens and rotate credentials outside version control.
