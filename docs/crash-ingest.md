# D1001 crash diagnostics ingest

`POST /v1/pixovue/diagnostics/crashes` accepts one sanitized D1001 crash summary. The route is separate from the GET API gate and does not change authentication behavior for existing endpoints. It has no read or delete API.

## Request and acknowledgment

Use HTTPS and `Content-Type: application/json`, with the existing `Authorization: Bearer <device token>` header. The token must already be in `PIXOVUE_DEVICE_TOKEN_HASHES` and its SHA-256 hash must map to the matching 16 lowercase hex device ID in `PIXOVUE_CRASH_DEVICE_IDS`.

The body has an exact key allowlist and a 4 KiB byte limit. `schema_version` is `1` and `board` is `D1001`. `record_id` is `<16 lowercase hex device id>-<8 lowercase hex boot id>-<8 lowercase hex sequence>`. The `device_opaque_id` must equal the server-side map value for the bearer token. Unknown keys, invalid enum/range values, malformed JSON, and identity mismatches are rejected. The API does not log request bodies or authorization headers.

On a new record, the response is HTTP 200 with exactly `{"record_id":"<record_id>"}`. An identical retry returns the same acknowledgment. The firmware may remove only that acknowledged record from its local queue. Reusing a record ID with different content returns 409. HTTP 429 means retain the record and honor `Retry-After`; timeout and 5xx responses mean retain and retry with backoff. A 401/403 is a diagnostics authentication or identity failure and must not change disaster API authentication state. No request is sent during fixture use unless the fixture endpoint is explicitly enabled.

The server accepts at most 10 new records per device per hour and 64 unexpired records per device. Rows expire after 30 days. Daily cleanup runs from the Worker's scheduled handler; its failure is isolated from other scheduled jobs. Raw core dumps are not accepted or stored.

## Enablement

The endpoint is disabled unless all three conditions hold: the `diagnostics` provider is selected in `PIXOVUE_PROVIDERS`, `PIXOVUE_CRASH_INGEST_ENABLED=true` is set, and the D1 binding is present. The checked-in config binds the feature flag as false otherwise. Keep the feature disabled by default.

For an explicitly isolated synthetic test, use a fixture Worker and disposable fixture D1, one disposable 43-character device bearer, and its SHA-256 hash in the normal device allowlist. Set `PIXOVUE_CRASH_INGEST_ENABLED=true` only for that fixture and set `PIXOVUE_CRASH_DEVICE_IDS` to `sha256-token-hash=16-hex-id`. Do not use a real device token, a real device record, or production bindings in fixture tests.

For a future live pilot, require separate operator approval before changing the live provider list or enabling the flag. Map only the intended D1001 token, store the map in the Worker secret binding, and review the D1 ID and migration target before applying anything. This repository change does not enable the live endpoint or deploy it.

## D1 migration and administrator operations

From `server/`, first review the migration plan against the intended database ID:

```sh
cf d1 migrations apply <D1_DATABASE_ID> --dir ./migrations --dry-run
```

Applying `0022_diagnostics_crashes.sql` to a live database requires explicit authorization for that database. After authorization, apply the ordered migration using the same command without `--dry-run`. Do not copy a production database ID into source, issues, or logs.

Reading and deleting records are administrator-only D1 operations. There is deliberately no device-facing GET, export, or delete route. Use an authorized Cloudflare profile with least-privilege D1 access. First preview a narrowly scoped query:

```sh
cf d1 query <D1_DATABASE_ID> --sql "SELECT device_id_hash, record_id, received_at, firmware_version, reset_reason_raw, payload_json FROM diagnostics_crashes WHERE device_id_hash='<64-hex-token-hash>' AND record_id='<record-id>'" --dry-run
```

Then execute the reviewed query without `--dry-run` only when the operator is authorized to access that device's diagnostics. Treat `device_id_hash` and `device_opaque_id` as linkable identifiers. Store any approved export in an access-controlled location, redact identifiers before sharing, and delete temporary exports promptly.

For a user-authorized deletion, preview the exact pair first, then execute the same statement without `--dry-run`:

```sh
cf d1 query <D1_DATABASE_ID> --sql "DELETE FROM diagnostics_crashes WHERE device_id_hash='<64-hex-token-hash>' AND record_id='<record-id>'" --dry-run
```

The daily retention job removes rows older than 30 days. Manual deletion is limited to an exact device hash and record ID; never use an unscoped table-wide delete for a user request.

## Local verification

Run `node --test test/crash-ingest.test.ts` from `server/`. The synthetic tests cover feature-off behavior, token and opaque-ID binding, exact schema validation, request-size limits, idempotent acknowledgment, conflicting duplicate IDs, per-device caps, retention cleanup, and the POST route while preserving the existing GET-only gate.
