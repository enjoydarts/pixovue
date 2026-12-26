import assert from 'node:assert/strict';
import test from 'node:test';
import { Miniflare } from 'miniflare';
import {
  buildNictWdcArchiveEnvelope,
  collectNictWdcArchive,
  NICT_WDC_ARCHIVE_UPSERT_SQL,
  NICT_WDC_CACHE_KEY,
} from '../src/nict-wdc-collection.ts';
import { NICT_WDC_STATIONS } from '../src/providers/nict-wdc-ionosonde.ts';
import { nictWdcByteRange } from '../src/providers/nict-wdc-range.ts';

const now = Math.floor(Date.parse('2026-12-26T07:45:00Z') / 1000);
const jstOffsetMs = 9 * 60 * 60 * 1000;

function stationArchive(station, startDay, slotIndex) {
  const columns = ['fmin', 'foE', "h'E", 'foEs', "h'Es", 'fbEs', 'foF1', "h'F", "h'F2", 'foF2', 'fxF2', 'M3F2',
    'fxI', 'hpF2', 'fxEs', 'ftEs', 'fxF1', 'FSPR', 'MUF', 'Es1', 'Es2', 'Es', 'W'];
  const header = `#${columns.join(',')}`.padEnd(250, ' ');
  const lines = [];
  const jstStart = startDay;
  for (let dayIndex = 0; dayIndex <= 2; dayIndex++) {
    lines.push(header);
    const count = dayIndex < 2 ? 96 : slotIndex + 1;
    for (let slot = 0; slot < count; slot++) {
      const atJst = new Date(jstStart.getTime() + dayIndex * 86_400_000 + slot * 900_000);
      const timestamp = atJst.toISOString().replace(/[-:TZ.]/g, '').slice(0, 14);
      const values = Array(24).fill('     ----');
      values[0] = station;
      values[1] = `${timestamp}:  100    `;
      values[10] = '  314    ';
      lines.push(values.join(','));
    }
  }
  const text = `${lines.join('\n')}\n`;
  return new TextEncoder().encode(text);
}

function wdcFetcher(options = {}) {
  const calls = [];
  const fetcher = async (input, init) => {
    const at = options.at ?? now;
    const url = new URL(String(input));
    const station = NICT_WDC_STATIONS.find((value) => url.pathname.includes(`factor-auto-${value}-`));
    assert.ok(station, url.pathname);
    calls.push(station);
    if (station === options.failStation) {
      return new Response(null, { status: options.status ?? 503, headers: { 'Retry-After': String(options.retryAfter ?? 120) } });
    }
    const range = nictWdcByteRange(at);
    assert.equal(init?.headers.Range, `bytes=${range.start}-${range.end}`);
    const jstNow = new Date(at * 1000 + jstOffsetMs);
    const currentDay = new Date(Date.UTC(jstNow.getUTCFullYear(), jstNow.getUTCMonth(), jstNow.getUTCDate()));
    currentDay.setUTCDate(currentDay.getUTCDate() - 2);
    const firstRangeDay = new Date(currentDay.getTime());
    const requested = stationArchive(station, firstRangeDay, Math.floor(jstNow.getUTCHours() * 4 + jstNow.getUTCMinutes() / 15));
    assert.equal(requested.byteLength, range.end - range.start + 1);
    return new Response(requested, { status: 206, headers: { 'Content-Range': `bytes ${range.start}-${range.end}/${range.totalBytes}` } });
  };
  return { calls, fetcher };
}

test('scheduled WDC collection is gated, bounded to one hourly four-file pass and stores an observed-time snapshot', async () => {
  const runtime = new Miniflare({
    workers: [{ config: {
      name: 'nict-wdc-collection',
      compatibilityDate: '2026-12-20',
      manifest: {
        mainModule: 'index.js',
        modules: { 'index.js': { type: 'esm', contents: 'export default { fetch() { return new Response() } }' } },
      },
      env: { DB: { type: 'd1', id: 'nict-wdc-collection' } },
    } }],
  });
  try {
    const db = await runtime.getD1Database('DB');
    await db.prepare(`CREATE TABLE scene_cache (
      scene TEXT PRIMARY KEY,
      json TEXT,
      expires_at INTEGER NOT NULL DEFAULT 0,
      lease_until INTEGER NOT NULL DEFAULT 0,
      lease_token TEXT
    );`).run();
    const idle = wdcFetcher();
    assert.equal((await collectNictWdcArchive(db, now, idle.fetcher)).status, 'disabled');
    assert.equal(idle.calls.length, 0);

    const manualRows = new Map(NICT_WDC_STATIONS.map((station) => [station, [
      { station, at: now, valueMHz: 3.14 }, { station, at: now + 900, valueMHz: null },
    ]]));
    const manual = buildNictWdcArchiveEnvelope(manualRows, now + 900, 'manual');
    assert.ok(manual);
    await db.prepare(NICT_WDC_ARCHIVE_UPSERT_SQL).bind(NICT_WDC_CACHE_KEY, manual.envelope, manual.expiresAt).run();

    const active = wdcFetcher();
    const result = await collectNictWdcArchive(db, now, active.fetcher, true);
    assert.equal(result.status, 'stored');
    assert.deepEqual(active.calls, [...NICT_WDC_STATIONS]);
    const stored = await db.prepare('SELECT json,expires_at FROM scene_cache WHERE scene=?1').bind(NICT_WDC_CACHE_KEY).first();
    const envelope = JSON.parse(stored.json);
    assert.equal(envelope.source, 'nict-wdc-archive-scheduled');
    assert.equal(envelope.observedAt, new Date(now * 1000).toISOString().replace('.000Z', 'Z'));
    assert.equal(stored.expires_at, now + 7 * 86_400);
    assert.equal(envelope.payload.stations.length, 4);
    assert.ok(envelope.payload.stations.every((station) => station.quality === 'valid'));

    const beforeDue = wdcFetcher();
    const notDue = await collectNictWdcArchive(db, now + 3_599, beforeDue.fetcher, true);
    assert.equal(notDue.status, 'not-due');
    assert.equal(beforeDue.calls.length, 0);
    const due = wdcFetcher({ at: now + 3_600 });
    assert.equal((await collectNictWdcArchive(db, now + 3_600, due.fetcher, true)).status, 'stored');
    assert.deepEqual(due.calls, [...NICT_WDC_STATIONS]);
  } finally {
    await runtime.dispose();
  }
});

test('an upstream failure keeps the existing manual snapshot and sets a retry floor', async () => {
  const runtime = new Miniflare({
    workers: [{ config: {
      name: 'nict-wdc-retain',
      compatibilityDate: '2026-12-20',
      manifest: {
        mainModule: 'index.js',
        modules: { 'index.js': { type: 'esm', contents: 'export default { fetch() { return new Response() } }' } },
      },
      env: { DB: { type: 'd1', id: 'nict-wdc-retain' } },
    } }],
  });
  try {
    const db = await runtime.getD1Database('DB');
    await db.prepare(`CREATE TABLE scene_cache (
      scene TEXT PRIMARY KEY,
      json TEXT,
      expires_at INTEGER NOT NULL DEFAULT 0,
      lease_until INTEGER NOT NULL DEFAULT 0,
      lease_token TEXT
    );`).run();
    const oldRows = new Map(NICT_WDC_STATIONS.map((station) => [station,
      [{ station, at: now - 900, valueMHz: station === 'OK426' ? null : 2.5 }]]));
    const manual = buildNictWdcArchiveEnvelope(oldRows, now, 'manual');
    assert.ok(manual, 'manual seed still permits a gap at one station');
    await db.prepare(NICT_WDC_ARCHIVE_UPSERT_SQL).bind(NICT_WDC_CACHE_KEY, manual.envelope, manual.expiresAt).run();

    const failing = wdcFetcher({ failStation: 'YG431', status: 503, retryAfter: 120 });
    const result = await collectNictWdcArchive(db, now, failing.fetcher, true);
    assert.equal(result.status, 'failed');
    assert.equal(result.station, 'YG431');
    assert.equal(result.stage, 'station_fetch');
    assert.equal(result.reason, 'unexpected_status');
    assert.equal(result.responseStatus, 503);
    assert.equal(result.retryAt, now + 3_600, 'Retry-After cannot accelerate the hourly cadence');
    assert.deepEqual(failing.calls, ['WK546', 'TO536', 'YG431']);
    const stillManual = await db.prepare('SELECT json FROM scene_cache WHERE scene=?1').bind(NICT_WDC_CACHE_KEY).first();
    assert.equal(JSON.parse(stillManual.json).source, 'nict-wdc-archive-manual');
    assert.equal(JSON.parse(stillManual.json).payload.stations.find((station) => station.station === 'OK426').quality, 'missing');

    const retry = wdcFetcher();
    const notDue = await collectNictWdcArchive(db, now + 3_599, retry.fetcher, true);
    assert.equal(notDue.status, 'not-due');
    assert.equal(retry.calls.length, 0);
  } finally {
    await runtime.dispose();
  }
});

test('a snapshot older than the stored envelope cannot overwrite it', async () => {
  const runtime = new Miniflare({
    workers: [{ config: {
      name: 'nict-wdc-monotonic',
      compatibilityDate: '2026-12-20',
      manifest: {
        mainModule: 'index.js',
        modules: { 'index.js': { type: 'esm', contents: 'export default { fetch() { return new Response() } }' } },
      },
      env: { DB: { type: 'd1', id: 'nict-wdc-monotonic' } },
    } }],
  });
  try {
    const db = await runtime.getD1Database('DB');
    await db.prepare(`CREATE TABLE scene_cache (
      scene TEXT PRIMARY KEY,
      json TEXT,
      expires_at INTEGER NOT NULL DEFAULT 0,
      lease_until INTEGER NOT NULL DEFAULT 0,
      lease_token TEXT
    );`).run();
    const freshRows = new Map(NICT_WDC_STATIONS.map((station) => [station,
      [{ station, at: now, valueMHz: 5.2 }]]));
    const fresh = buildNictWdcArchiveEnvelope(freshRows, now + 3_600, 'manual');
    assert.ok(fresh);
    await db.prepare(NICT_WDC_ARCHIVE_UPSERT_SQL).bind(NICT_WDC_CACHE_KEY, fresh.envelope, fresh.expiresAt).run();

    const oldRows = new Map(NICT_WDC_STATIONS.map((station) => [station,
      [{ station, at: now - 900, valueMHz: 2.5 }]]));
    const older = buildNictWdcArchiveEnvelope(oldRows, now, 'scheduled');
    assert.ok(older);
    const before = await db.prepare('SELECT json FROM scene_cache WHERE scene=?1').bind(NICT_WDC_CACHE_KEY).first();
    const result = await db.prepare(NICT_WDC_ARCHIVE_UPSERT_SQL).bind(NICT_WDC_CACHE_KEY, older.envelope, older.expiresAt).run();
    const after = await db.prepare('SELECT json FROM scene_cache WHERE scene=?1').bind(NICT_WDC_CACHE_KEY).first();
    assert.equal(result.meta.changes, 0);
    assert.equal(after.json, before.json);
  } finally {
    await runtime.dispose();
  }
});

test('scheduled snapshot timestamps stop at the newest measured value when blank archive rows follow it', () => {
  const rows = new Map(NICT_WDC_STATIONS.map((station) => [station, [
    { station, at: now - 900, valueMHz: 4.2 },
    { station, at: now, valueMHz: null },
  ]]));
  const scheduled = buildNictWdcArchiveEnvelope(rows, now, 'scheduled');
  const manual = buildNictWdcArchiveEnvelope(rows, now, 'manual');
  assert.ok(scheduled);
  assert.ok(manual);
  assert.equal(scheduled.observedAt, now - 900);
  assert.equal(JSON.parse(scheduled.envelope).payload.stations[0].observedAt, now - 900);
  assert.equal(manual.observedAt, now, 'manual archive timestamp keeps the final source row');
});
