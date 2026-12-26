import assert from 'node:assert/strict';
import test from 'node:test';
import worker, { handle, hashToken, type Env } from '../src/index.ts';
import { NICT_PUBLIC_SOURCES, NICT_WDC_COLLECTION_MINUTE, nictPublicSnapshot, nictScheduledFileAllowed, nictWdcScheduleAllowed } from '../src/nict-public-sources.ts';

const now = new Date('2026-12-25T15:00:00Z');
const epoch = now.getTime() / 1000;

test('NICT source gates keep unverified sources out of the HTTP scheduler', () => {
  assert.equal(new Set(NICT_PUBLIC_SOURCES.map((source) => source.flag)).size, 5);
  for (const source of NICT_PUBLIC_SOURCES) {
    assert.equal(nictScheduledFileAllowed(source, false), false);
    assert.equal(nictScheduledFileAllowed(source, true), false);
  }
  assert.equal(nictWdcScheduleAllowed(true), false);
  assert.equal(nictWdcScheduleAllowed(false, true), false);
  assert.equal(nictWdcScheduleAllowed(true, true), true);
});

test('an hourly live tick cannot enable WDC acquisition with the flag alone', async () => {
  let reads = 0;
  const DB = { prepare() { ++reads; throw new Error('WDC collection unexpectedly attempted'); } } as unknown as Env['DB'];
  await worker.scheduled({ scheduledTime: now.getTime() + NICT_WDC_COLLECTION_MINUTE * 60_000 },
    { MODE: 'live', DB, PIXOVUE_NICT_WDC_ARCHIVE_ENABLED: 'true' }, {} as Parameters<typeof worker.scheduled>[2]);
  assert.equal(reads, 0);
});

test('only synthetic snapshots contain the four stations, SEDA and report examples', () => {
  const fixture = nictPublicSnapshot(true, epoch);
  assert.deepEqual(fixture.stations.map((row) => row.station), ['WK546', 'TO536', 'YG431', 'OK426']);
  assert.ok(fixture.stations.some((row) => row.foF2MHz === null && row.observedAt === null));
  assert.ok(fixture.stations.some((row) => row.points.length === 24 && row.points.includes(null)));
  assert.ok(fixture.radiation.some((row) => row.particle === 'electron' && row.value < 0));
  assert.ok(fixture.radiation.some((row) => row.particle === 'proton'));
  assert.equal(fixture.reports.length, 2);
  assert.ok(fixture.reports.every((row) => row.issuedAt === null));
  for (const key of ['stations', 'radiation', 'reports'] as const) {
    assert.deepEqual(nictPublicSnapshot(false, epoch)[key], []);
  }
});

test('authenticated snapshot adds small NICT metadata with no outbound request when disabled', async () => {
  const token = 'N'.repeat(43);
  const url = 'https://fixtures.invalid/v1/pixovue/space-weather/alerts';
  const env = { MODE: 'live', PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token) };
  const noFetch = async () => { throw new Error('unexpected outbound request'); };
  assert.equal((await handle(new Request(url), env, now, noFetch)).status, 401);
  const authorization = { Authorization: `Bearer ${token}` };
  const response = await handle(new Request(url, { headers: authorization }), env, now, noFetch);
  const snapshot = await response.json() as { nict: ReturnType<typeof nictPublicSnapshot>; active: unknown[] };
  assert.equal(response.status, 200);
  assert.equal(snapshot.nict.synthetic, false);
  assert.deepEqual(snapshot.nict.stations, []);
  assert.deepEqual(snapshot.active, []);
  const etag = response.headers.get('ETag');
  assert.ok(etag);
  const revalidation = await handle(new Request(url, { headers: { ...authorization, 'If-None-Match': etag } }),
    env, new Date(now.getTime() + 60_000), noFetch);
  assert.equal(revalidation.status, 304);
  const fixture = await handle(new Request(url, { headers: authorization }), { ...env, MODE: 'fixture' }, now, noFetch);
  assert.equal(fixture.status, 200);
  const body = await fixture.text();
  assert.ok(Buffer.byteLength(body) < 12 * 1024);
  assert.equal(JSON.parse(body).nict.stations.length, 4);
  assert.ok(JSON.parse(body).active.every((event: { notificationEligibleUntil?: number }) =>
    event.notificationEligibleUntil === undefined));
});
