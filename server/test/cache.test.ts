import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { makeEnvelope, SourceError, unavailable, type Envelope } from '../src/types.ts';
import { readScene } from '../src/cache.ts';
type SqlInputValue = null | number | bigint | string | NodeJS.ArrayBufferView;

function d1() {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(`CREATE TABLE scene_cache (
    scene TEXT PRIMARY KEY,
    json TEXT,
    expires_at INTEGER NOT NULL DEFAULT 0,
    lease_until INTEGER NOT NULL DEFAULT 0,
    lease_token TEXT
  )`);
  const db = {
    prepare(sql: string) {
      return {
        bind(...values: unknown[]) {
          const statement = sqlite.prepare(sql);
          const args = values as SqlInputValue[];
          return {
            first: async <T>() => (statement.get(...args) as T | undefined) ?? null,
            all: async <T>() => ({ results: statement.all(...args) as T[] }),
            run: async () => {
              const result = statement.run(...args);
              return { meta: { changes: Number(result.changes) } };
            },
          };
        },
      };
    },
  } as unknown as D1Database;
  return { db, sqlite };
}

const source = 'test-source';
const baseTime = new Date('2026-12-20T00:00:00Z');
const instant = (seconds: number) => new Date(baseTime.getTime() + seconds * 1000);
const ok = (now: Date, value: string, ttl = 10): Envelope<unknown> =>
  makeEnvelope(source, now.toISOString(), now, ttl, { value });

test('reuses a fresh cache entry without invoking the loader again', async () => {
  const { db } = d1();
  let calls = 0;
  const first = await readScene(db, 'news', source, baseTime, async () => { calls++; return ok(baseTime, 'first'); });
  const second = await readScene(db, 'news', source, instant(5), async () => { calls++; return ok(instant(5), 'second'); });
  assert.equal(calls, 1);
  assert.deepEqual(second, first);
  assert.equal(second.payload && (second.payload as { value: string }).value, 'first');
});

test('refreshes expired data, serves stale on unavailable source, then stops serving it after stale limit', async () => {
  const { db } = d1();
  await readScene(db, 'journey', source, baseTime, async () => ok(baseTime, 'last-good', 10));
  const stale = await readScene(db, 'journey', source, instant(31), async () => null);
  assert.equal(stale.status, 'stale');
  assert.deepEqual(stale.payload, { value: 'last-good' });
  let calls = 0;
  const unavailableNow = await readScene(db, 'journey', source, instant(3_672), async () => { calls++; return null; });
  assert.equal(calls, 1);
  assert.equal(unavailableNow.status, 'unavailable');
  assert.equal(unavailableNow.payload, null);
  assert.equal(unavailableNow.source, source);
});

test('uses the provider retry delay to suppress repeated requests', async () => {
  const { db } = d1();
  let calls = 0;
  const throttled = () => { calls++; throw new SourceError(429, 120); };
  const first = await readScene(db, 'weather', source, baseTime, throttled);
  assert.equal(first.status, 'unavailable');
  const cached = await readScene(db, 'weather', source, instant(119), throttled);
  assert.equal(cached.status, 'unavailable');
  assert.equal(calls, 1);
  await readScene(db, 'weather', source, instant(120), async () => { calls++; return ok(instant(120), 'recovered'); });
  assert.equal(calls, 2);
});

test('weather cache preserves the original fetch time and expires after three hours', async () => {
  const { db } = d1();
  await readScene(db, 'weather', source, baseTime, async () => ok(baseTime, 'forecast', 1800));
  const stale = await readScene(db, 'weather', source, instant(1801), async () => null);
  assert.equal(stale.status, 'stale');
  assert.equal(stale.fetchedAt, baseTime.toISOString().replace('.000Z', 'Z'));
  assert.equal((await readScene(db, 'weather', source, instant(10801), async () => null)).status, 'unavailable');
});

test('only one concurrent request owns the lease and the lease is released after fetch', async () => {
  const { db } = d1();
  let finish!: (value: Envelope<unknown>) => void;
  const pending = new Promise<Envelope<unknown>>((resolvePromise) => { finish = resolvePromise; });
  let secondLoaderCalls = 0;
  const firstPromise = readScene(db, 'indoor', source, baseTime, () => pending);
  const competing = await readScene(db, 'indoor', source, baseTime, async () => { secondLoaderCalls++; return ok(baseTime, 'wrong'); });
  assert.equal(secondLoaderCalls, 0);
  assert.equal(competing.status, 'unavailable');
  finish(ok(baseTime, 'winner'));
  const winner = await firstPromise;
  assert.deepEqual(winner.payload, { value: 'winner' });
  const afterLease = await readScene(db, 'indoor', source, instant(31), async () => { secondLoaderCalls++; return ok(instant(31), 'new'); });
  assert.equal(secondLoaderCalls, 1);
  assert.deepEqual(afterLease.payload, { value: 'new' });
});

test('returns stale data after an upstream error but bounds stale lifetime', async () => {
  const { db } = d1();
  await readScene(db, 'astronomy', source, baseTime, async () => ok(baseTime, 'sky', 10));
  const stale = await readScene(db, 'astronomy', source, instant(31), async () => { throw new SourceError(503, 5); });
  assert.equal(stale.status, 'stale');
  assert.deepEqual(stale.payload, { value: 'sky' });
  const expired = await readScene(db, 'astronomy', source, instant(86_411), async () => null);
  assert.equal(expired.status, 'unavailable');
  assert.equal(expired.payload, null);
  assert.equal(unavailable(source, instant(86_411)).status, 'unavailable');
});

test('does not expose expired stale data during a long Retry-After reservation', async () => {
  const { db } = d1();
  await readScene(db, 'news', source, baseTime, async () => ok(baseTime, 'last-good', 10));
  const stale = await readScene(db, 'news', source, instant(31), async () => { throw new SourceError(429, 7200); });
  assert.equal(stale.status, 'stale');
  let calls = 0;
  const expired = await readScene(db, 'news', source, instant(3601), async () => { calls++; return null; });
  assert.equal(calls, 0);
  assert.equal(expired.status, 'unavailable');
  assert.equal(expired.payload, null);
});
