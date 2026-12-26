import assert from 'node:assert/strict';
import test from 'node:test';
import {readFileSync} from 'node:fs';
import { DatabaseSync } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { makeEnvelope, SourceError, unavailable, type Envelope } from '../src/types.ts';
import { readScene } from '../src/cache.ts';
import { pruneScopedScenes, readScopedScene } from '../src/scoped-cache.ts';
type SqlInputValue = null | number | bigint | string | NodeJS.ArrayBufferView;

function d1(beforeRun?: (sqlite: DatabaseSync, sql: string) => void) {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(`CREATE TABLE scene_cache (
    scene TEXT PRIMARY KEY,
    json TEXT,
    expires_at INTEGER NOT NULL DEFAULT 0,
    lease_until INTEGER NOT NULL DEFAULT 0,
    lease_token TEXT
  )`);
  sqlite.exec(`CREATE TABLE scene_scoped_cache (
    scene TEXT NOT NULL, scope_key TEXT NOT NULL, json TEXT,
    expires_at INTEGER NOT NULL DEFAULT 0, lease_until INTEGER NOT NULL DEFAULT 0,
    lease_token TEXT, last_access INTEGER NOT NULL, PRIMARY KEY(scene,scope_key)
  ); CREATE INDEX idx_scene_scoped_cache_last_access ON scene_scoped_cache(last_access);
  CREATE TABLE scoped_fetch_state(source TEXT PRIMARY KEY,scope_key TEXT NOT NULL,last_attempt INTEGER NOT NULL);`);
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
              beforeRun?.(sqlite, sql);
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

test('scoped cache migration creates a last-access index and one-row provider movement budget',()=>{
 const sqlite=new DatabaseSync(':memory:');
 sqlite.exec(readFileSync(new URL('../migrations/0017_scene_scoped_cache.sql',import.meta.url),'utf8'));
 const index=sqlite.prepare("SELECT name FROM sqlite_master WHERE type='index' AND name='idx_scene_scoped_cache_last_access'").get() as {name:string}|undefined;
 assert.equal(index?.name,'idx_scene_scoped_cache_last_access');
 sqlite.prepare('INSERT INTO scoped_fetch_state(source,scope_key,last_attempt) VALUES(?,?,?)').run('air','cell-a',1);
 assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM scoped_fetch_state').get()?.n,1);
});

test('reuses a fresh cache entry without invoking the loader again', async () => {
  const { db } = d1();
  let calls = 0;
  const first = await readScene(db, 'news', source, baseTime, async () => { calls++; return ok(baseTime, 'first'); });
  const second = await readScene(db, 'news', source, instant(5), async () => { calls++; return ok(instant(5), 'second'); });
  assert.equal(calls, 1);
  assert.deepEqual(second, first);
  assert.equal(second.payload && (second.payload as { value: string }).value, 'first');
});

test('scoped cache separates cells, throttles new-cell fetches, and prunes by indexed last access', async () => {
  const {db,sqlite}=d1();
  let calls=0;
  const first=await readScopedScene(db,'air_quality','cell-a','open-meteo-air-quality',baseTime,
    async()=>{calls++;return ok(baseTime,'a',3600)},
    {maxStaleSeconds:10800,minimumNewScopeIntervalSeconds:900,scopeFamily:'air-quality'});
  const hit=await readScopedScene(db,'air_quality','cell-a','open-meteo-air-quality',instant(5),
    async()=>{calls++;return ok(instant(5),'wrong')},
    {maxStaleSeconds:10800,minimumNewScopeIntervalSeconds:900,scopeFamily:'air-quality'});
  const throttled=await readScopedScene(db,'air_quality','cell-b','open-meteo-air-quality',instant(30),
    async()=>{calls++;return ok(instant(30),'b')},
    {maxStaleSeconds:10800,minimumNewScopeIntervalSeconds:900,scopeFamily:'air-quality'});
  assert.equal(first.payload && (first.payload as {value:string}).value,'a');
  assert.deepEqual(hit,first);
  assert.equal(throttled.status,'unavailable');
  assert.equal(calls,1);
  const second=await readScopedScene(db,'air_quality','cell-b','open-meteo-air-quality',instant(901),
    async()=>{calls++;return ok(instant(901),'b')},
    {maxStaleSeconds:10800,minimumNewScopeIntervalSeconds:900,scopeFamily:'air-quality'});
  assert.equal(second.payload && (second.payload as {value:string}).value,'b');
  assert.equal(calls,2);
  sqlite.prepare('UPDATE scene_scoped_cache SET last_access=?1 WHERE scope_key=?2').run(instant(-8*86400).getTime()/1000,'cell-a');
  assert.equal(await pruneScopedScenes(db,baseTime,10),1);
  assert.equal(sqlite.prepare('SELECT COUNT(*) n FROM scene_scoped_cache').get()?.n,1);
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

for (const status of ['ok', 'stale'] as const) {
  test(`weather cache reads the ${status} snapshot written before lease acquisition`, async t => {
    const previous = ok(baseTime, 'previous');
    const latest = { ...ok(instant(30), 'latest', status === 'ok' ? 120 : 10), status };
    const expiry = instant(150).getTime() / 1000;
    let leaseAttempts = 0;
    const { db, sqlite } = d1((connection, sql) => {
      if (!sql.startsWith('INSERT INTO scene_cache(')) return;
      leaseAttempts++;
      connection.prepare('UPDATE scene_cache SET json=?1,expires_at=?2 WHERE scene=?3')
        .run(JSON.stringify(latest), expiry, 'weather');
    });
    t.after(() => sqlite.close());
    sqlite.prepare('INSERT INTO scene_cache(scene,json,expires_at) VALUES(?,?,?)')
      .run('weather', JSON.stringify(previous), instant(10).getTime() / 1000);

    const waits: number[] = [];
    let calls = 0;
    const result = await readScene(db, 'weather', source, instant(41), async () => {
      calls++;
      return null;
    }, undefined, seconds => waits.push(seconds));

    assert.equal(leaseAttempts, 1);
    assert.equal(calls, 0);
    assert.deepEqual(result, latest);
    assert.deepEqual(waits, status === 'ok' ? [109] : []);
  });
}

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
