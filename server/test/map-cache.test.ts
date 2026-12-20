import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { cachedJourneyMap, readJourneyMap } from '../src/map-cache.ts';

function fixtureDb(): D1Database {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(`CREATE TABLE journey_maps(area_key TEXT PRIMARY KEY,id TEXT UNIQUE,png BLOB,expires_at INTEGER)`);
  return { prepare(query: string) {
    const prepared = sqlite.prepare(query);
    return { bind(...values: unknown[]) {
      const args = values.map(v => v instanceof ArrayBuffer ? new Uint8Array(v) : v) as
        (null | string | number | bigint | NodeJS.ArrayBufferView)[];
      return {
        first: async <T>() => (prepared.get(...args) as T | undefined) ?? null,
        run: async () => ({ meta: { changes: Number(prepared.run(...args).changes) } }),
      };
    }};
  }} as unknown as D1Database;
}

function pngHeader(): Uint8Array {
  const png = new Uint8Array(33);
  const view = new DataView(png.buffer);
  view.setUint32(0, 0x89504e47); view.setUint32(4, 0x0d0a1a0a);
  view.setUint32(8, 13); view.setUint32(12, 0x49484452);
  view.setUint32(16, 512); view.setUint32(20, 512);
  return png;
}

test('retains opaque map ID and image for the cached coarse area only until expiration', async () => {
  const db = fixtureDb();
  const now = new Date('2026-12-20T00:00:00Z');
  let loads = 0;
  const loader = async () => { loads++; return pngHeader(); };
  const first = await cachedJourneyMap(db, 'synthetic-area', now, loader);
  assert.ok(first);
  assert.equal(first.width, 512);
  const again = await cachedJourneyMap(db, 'synthetic-area', now, loader);
  assert.deepEqual(again, first);
  assert.equal(loads, 1);
  assert.deepEqual(await readJourneyMap(db, first.id, now), pngHeader());
  assert.equal(await readJourneyMap(db, first.id, new Date(now.getTime() + 86_400_000)), null);
  assert.equal(await readJourneyMap(db, '../synthetic-area', now), null);
});

test('rejects wrong image dimensions and does not cache an invalid response', async () => {
  const db = fixtureDb();
  const wrong = pngHeader();
  new DataView(wrong.buffer).setUint32(16, 256);
  assert.equal(await cachedJourneyMap(db, 'invalid-region', new Date(), async () => wrong), null);
});

test('map image requires an authenticated live device and active location consent', async () => {
  const { handle, hashToken } = await import('../src/index.ts');
  const db = fixtureDb(), now = new Date('2026-12-20T00:00:00Z');
  const map = await cachedJourneyMap(db, 'synthetic-area', now, async () => pngHeader());
  assert.ok(map);
  const token = 'A'.repeat(43);
  const env = { DB: db, MODE: 'live', PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token),
    GEOLOGKIT_ENABLED: 'true', GEOLOGKIT_MAP_ENABLED: 'true', GEOLOGKIT_LOCATION_CONSENT: 'true' };
  const url = `https://pixovue.test/v1/pixovue/journey/map/${map.id}`;
  const request = () => new Request(url, { headers: { Authorization: `Bearer ${token}` } });
  assert.equal((await handle(new Request(url), env, now)).status, 401);
  assert.equal((await handle(request(), { ...env, GEOLOGKIT_LOCATION_CONSENT: 'false' }, now)).status, 404);
  const response = await handle(request(), env, now);
  assert.equal(response.status, 200);
  assert.equal(response.headers.get('Content-Type'), 'image/png');
  assert.equal(response.headers.get('Content-Length'), String(pngHeader().length));
  assert.deepEqual(new Uint8Array(await response.arrayBuffer()), pngHeader());
});
