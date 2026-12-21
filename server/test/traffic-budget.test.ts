import test from 'node:test';
import assert from 'node:assert/strict';
import { DatabaseSync } from 'node:sqlite';
import { readFileSync } from 'node:fs';
import type { D1Database } from '@cloudflare/workers-types';
import { reserveTraffic, deferTraffic, recordTrafficAuthFailure } from '../src/traffic-budget.ts';

function database() {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0004_traffic_budget.sql', import.meta.url), 'utf8'));
  sqlite.exec(readFileSync(new URL('../migrations/0005_traffic_auth_recovery.sql', import.meta.url), 'utf8'));
  const db = { prepare(sql: string) {
    return { bind(...values: number[]) {
      // SQLite's node driver accepts named numbered parameters as an object.
      const args = Object.fromEntries(values.map((value, i) => [String(i + 1), value]));
      const statement = sqlite.prepare(sql);
      return {
        run: async () => ({meta:{changes:Number(statement.run(args).changes)}}),
        first: async <T>() => (statement.get(args) as T | undefined) ?? null,
      };
    }};
  }} as unknown as D1Database;
  return {db, sqlite};
}
const start = Math.floor(Date.parse('2026-12-31T23:00:00Z') / 1000);
test('one concurrent request reserves dispatch, cooldown and interval survive retries', async () => {
  const {db,sqlite} = database();
  const results = await Promise.all(Array.from({length:10}, () => reserveTraffic(db,start,1800,10)));
  assert.equal(results.filter(r=>r.allowed).length,1);
  assert.equal(results.find(r=>!r.allowed)?.nextAt,start+1800);
  await deferTraffic(db,start+3600);
  assert.deepEqual(await reserveTraffic(db,start+1800,1800,10),{allowed:false,nextAt:start+3600});
  assert.equal((await reserveTraffic(db,start+3600,1800,10)).allowed,true);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM traffic_dispatches').get()?.count,2);
  sqlite.close();
});
test('rolling limit holds across UTC month boundaries and expires only after 31 days', async () => {
  const {db} = database();
  assert.equal((await reserveTraffic(db,start,1800,2)).allowed,true);
  assert.equal((await reserveTraffic(db,start+1800,1800,2)).allowed,true);
  const denied = await reserveTraffic(db,start+3600,1800,2);
  assert.deepEqual(denied,{allowed:false,nextAt:start+31*86400+1});
  assert.equal((await reserveTraffic(db,start+31*86400+1,1800,2)).allowed,true);
});

test('operator recovery after an auth rejection preserves the charged reservation', async () => {
  const {db,sqlite} = database();
  assert.equal((await reserveTraffic(db,start,3600,2)).allowed,true);
  await recordTrafficAuthFailure(db,start);
  assert.equal((await reserveTraffic(db,start+1,3600,2)).allowed,false);
  sqlite.exec('UPDATE traffic_budget SET cooldown_until=0 WHERE id=1');
  assert.equal((await reserveTraffic(db,start+2,3600,2)).allowed,true);
  assert.equal((await reserveTraffic(db,start+3602,3600,2)).allowed,false);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM traffic_dispatches').get()?.count,2);
  sqlite.close();
});
