import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { NICT_DAILY_REPORT_CACHE_KEY, NICT_DAILY_REPORT_RETENTION_SECONDS,
  readNictDailyReport, saveNictDailyReport, type NictDailyMailReceipt } from '../src/nict-mail-store.ts';

type SqlInputValue = null | number | bigint | string | NodeJS.ArrayBufferView;
function database() {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(`CREATE TABLE scene_cache (
    scene TEXT PRIMARY KEY, json TEXT, expires_at INTEGER NOT NULL DEFAULT 0,
    lease_until INTEGER NOT NULL DEFAULT 0, lease_token TEXT
  )`);
  const db = { prepare(sql: string) { return { bind(...values: unknown[]) {
    const statement = sqlite.prepare(sql), args = values as SqlInputValue[];
    return {
      first: async <T>() => (statement.get(...args) as T | undefined) ?? null,
      run: async () => { const result = statement.run(...args); return { meta: { changes: Number(result.changes) } }; },
    };
  } }; } } as unknown as D1Database;
  return { db, sqlite };
}

const issue = Math.floor(Date.parse('2026-12-26T00:00:00Z') / 1000);
const receipt = (issuedAt: number, receivedAt = issuedAt + 30): NictDailyMailReceipt => ({
  category: 'daily', label: '今日の宇宙天気情報', issuedAt, receivedAt,
});

test('stores one compact daily report and reads the same typed snapshot', async () => {
  const { db, sqlite } = database();
  assert.equal(await saveNictDailyReport(db, receipt(issue)), true);
  assert.deepEqual(await readNictDailyReport(db, issue + 31), {
    label: '今日の宇宙天気情報', category: 'daily', issuedAt: issue, receivedAt: issue + 30,
  });
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM scene_cache').get()?.count, 1);
  const stored = String(sqlite.prepare('SELECT json FROM scene_cache WHERE scene=?').get(NICT_DAILY_REPORT_CACHE_KEY)?.json);
  assert.deepEqual(Object.keys(JSON.parse(stored)).sort(), ['category', 'issuedAt', 'label', 'receivedAt']);
  assert.equal(stored.includes('@'), false);
  assert.equal(stored.includes('本文'), false);
});

test('duplicate retries are idempotent and older reports cannot replace newer reports', async () => {
  const { db } = database();
  assert.equal(await saveNictDailyReport(db, receipt(issue)), true);
  assert.equal(await saveNictDailyReport(db, { ...receipt(issue), receivedAt: issue + 1800 }), false);
  assert.equal(await saveNictDailyReport(db, receipt(issue - 3600)), false);
  assert.equal((await readNictDailyReport(db, issue + 31))?.issuedAt, issue);
  assert.equal(await saveNictDailyReport(db, receipt(issue + 3600)), true);
  assert.equal((await readNictDailyReport(db, issue + 3631))?.issuedAt, issue + 3600);
});

test('rejects non-daily or unsafe timestamps and expires a retained report', async () => {
  const { db } = database();
  assert.equal(await saveNictDailyReport(db, { ...receipt(issue), category: 'weekly' }), false);
  assert.equal(await saveNictDailyReport(db, { ...receipt(issue), issuedAt: null }), false);
  assert.equal(await saveNictDailyReport(db, { ...receipt(issue), issuedAt: Number.MAX_SAFE_INTEGER + 1 }), false);
  assert.equal(await saveNictDailyReport(db, receipt(issue)), true);
  assert.equal(await readNictDailyReport(db, issue + 30 + NICT_DAILY_REPORT_RETENTION_SECONDS), null);
});

test('uses a reliable short Japanese label when the parsed title is unusable', async () => {
  const { db } = database();
  assert.equal(await saveNictDailyReport(db, { ...receipt(issue), label: '\n' }), true);
  assert.equal((await readNictDailyReport(db, issue + 31))?.label, 'NICT 日報');
});
