import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import { Miniflare } from 'miniflare';
import { handle, hashToken } from '../src/index.ts';
import { pollSpaceWeatherAlerts, spaceWeatherAlertFeedUrls } from '../src/space-weather-alerts-store.ts';

const now = new Date('2026-12-25T12:00:00Z');
const later = (seconds) => new Date(now.getTime() + seconds * 1000);
const path = 'https://example.invalid/v1/pixovue/space-weather/alerts';
const token = 'S'.repeat(43);
const request = (headers = {}) => new Request(path, {
  headers: { Authorization: `Bearer ${token}`, ...headers },
});

const bulletin = {
  product_id: 'K07A',
  issue_datetime: '2026-12-25 11:58:00.000',
  message: [
    'Space Weather Message Code: ALTK07',
    'Serial Number: 1',
    'Issue Time: 2026 Dec 25 1158 UTC',
    'ALERT: Geomagnetic K-index of 7',
    'Threshold Reached: 2026 Dec 25 1150 UTC',
    'NOAA Scale: G3 - Strong',
  ].join('\n'),
};
const bodies = {
  alerts: [bulletin],
  xray: [{ time_tag: '2026-12-25T11:59:00Z', energy: '0.1-0.8nm', flux: 1.2e-4 }],
  scales: {
    0: { DateStamp: '2026-12-25', TimeStamp: '11:59:00',
      R: { Scale: '3' }, S: { Scale: '0' }, G: { Scale: '3' } },
    1: { DateStamp: '2026-12-27', TimeStamp: '12:00:00',
      R: { MinorProb: '20', MajorProb: '5' }, S: { Prob: '10' }, G: { Scale: '4' } },
  },
  protons: [{ time_tag: '2026-12-25T11:59:00Z', energy: '>=10 MeV', flux: 2 }],
  kp: [
    { time_tag: '2026-12-25T11:00:00Z', kp: 7, observed: 'observed' },
    { time_tag: '2026-12-27T11:00:00Z', kp: 6, observed: 'predicted' },
  ],
};

test('fixture and disabled responses use the existing device authentication', async () => {
  const auth = { PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token) };
  const fixtureEnv = { ...auth, MODE: 'fixture' };
  const synthetic = await handle(request(), fixtureEnv, now);
  assert.equal(synthetic.status, 200);
  assert.equal(synthetic.headers.get('Vary'), 'Authorization');
  const fixture = await synthetic.json();
  assert.equal(fixture.synthetic, true);
  assert.ok(fixture.active.length > 0);
  assert.ok([...fixture.active, ...fixture.recent].every((event) => !event.notificationEligibleUntil));
  const legacyPath = 'https://example.invalid/v1/pixovue/scenes/space_weather';
  const legacy = await handle(new Request(legacyPath, { headers: request().headers }), fixtureEnv, now);
  assert.equal(legacy.status, 200);
  assert.ok((await legacy.json()).payload);
  const disabledEnv = { ...auth, MODE: 'live' };
  const disabled = await handle(request(), disabledEnv, now);
  assert.equal((await disabled.json()).coverage, 'disabled');
  const disabledEtag = disabled.headers.get('ETag');
  assert.ok(disabledEtag);
  assert.equal((await handle(request({ 'If-None-Match': disabledEtag }), disabledEnv, later(1))).status, 304);
});

test('D1 leases, conditional polling and stale authenticated snapshots use the real SQL binding', async () => {
  const runtime = new Miniflare({
    workers: [{ config: {
      name: 'space-alerts-integration',
      compatibilityDate: '2026-12-20',
      manifest: {
        mainModule: 'index.js',
        modules: { 'index.js': { type: 'esm', contents: 'export default { fetch() { return new Response() } }' } },
      },
      env: { DB: { type: 'd1', id: 'space-alerts-integration' } },
    } }],
  });
  try {
    const db = await runtime.getD1Database('DB');
    const migration = await readFile(new URL('../migrations/0020_space_weather_alerts.sql', import.meta.url), 'utf8');
    await db.batch(migration.split(';').map((sql) => sql.trim()).filter(Boolean).map((sql) => db.prepare(sql)));
    const env = {
      MODE: 'live', DB: db, PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED: 'true',
      PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token),
    };
    const readControl = () => db.prepare('SELECT revision, owner FROM space_weather_alerts_control WHERE id=1').first();
    assert.equal((await handle(new Request(path), env, now)).status, 401);
    const cold = await handle(request(), env, now);
    assert.equal((await cold.json()).coverage, 'unknown');
    assert.equal((await readControl()).revision, 0);

    const called = [];
    const upstream = async (input, init) => {
      const feed = Object.keys(bodies).find((key) => spaceWeatherAlertFeedUrls[key] === String(input));
      assert.ok(feed, String(input));
      assert.equal(init?.redirect, 'manual');
      called.push(feed);
      if (new Headers(init?.headers).get('if-none-match') === '"synthetic"')
        return new Response(null, { status: 304 });
      return Response.json(bodies[feed], { headers: { ETag: '"synthetic"' } });
    };
    await Promise.all([pollSpaceWeatherAlerts(db, now, upstream), pollSpaceWeatherAlerts(db, now, upstream)]);
    assert.deepEqual(called.sort(), Object.keys(bodies).sort());
    const afterFirst = await readControl();
    assert.equal(afterFirst.revision, 1);
    assert.equal(afterFirst.owner, null);

    const first = await handle(request(), env, now);
    assert.equal(first.status, 200);
    const etag = first.headers.get('ETag');
    assert.ok(etag);
    const snapshot = await first.json();
    assert.equal(snapshot.revision, 1);
    assert.equal(snapshot.synthetic, false);
    assert.ok(snapshot.active.some((event) => event.family === 'geomagnetic' && event.origin === 'official'));
    for (const source of ['noaa-scales', 'noaa-kp']) {
      const health = snapshot.sourceHealth.find((item) => item.source === source);
      assert.ok(health, source);
      assert.equal(Object.hasOwn(health, 'issueAt'), false, `${source} forecast validity is not an issue time`);
    }
    assert.equal((await handle(request({ 'If-None-Match': etag }), env, later(1))).status, 304);
    assert.deepEqual(await readControl(), afterFirst);

    called.length = 0;
    await pollSpaceWeatherAlerts(db, later(60), upstream);
    assert.deepEqual(called.sort(), ['alerts', 'xray']);
    const state = await db.prepare("SELECT observed_at, fetched_at FROM space_weather_alerts_feed WHERE feed='xray'").first();
    assert.equal(state.observed_at, now.getTime() / 1000 - 60);
    assert.equal(state.fetched_at, later(60).getTime() / 1000);

    const limit = async () => new Response(null, { status: 429, headers: { 'Retry-After': '300' } });
    await pollSpaceWeatherAlerts(db, later(120), limit);
    const feedHealth = await db.prepare("SELECT reason, circuit_until FROM space_weather_alerts_feed WHERE feed='xray'").first();
    assert.equal(feedHealth.reason, 'rate_limited');
    assert.ok(feedHealth.circuit_until >= later(420).getTime() / 1000);
    const beforeStale = await readControl();
    const stale = await handle(request(), env, later(14_400));
    const old = await stale.json();
    assert.notEqual(old.coverage, 'fresh');
    assert.ok(old.active.every((event) => event.notificationEligibleUntil === undefined));
    assert.deepEqual(await readControl(), beforeStale);

    const waiting = Promise.withResolvers();
    const resume = Promise.withResolvers();
    const overdue = pollSpaceWeatherAlerts(db, later(14_400), async (input, init) => {
      waiting.resolve();
      await resume.promise;
      return upstream(input, init);
    });
    try {
      await Promise.race([waiting.promise, overdue.then(() => assert.fail('lease was not acquired'))]);
      await pollSpaceWeatherAlerts(db, later(14_460), upstream);
    } finally {
      resume.resolve();
      await overdue;
    }
    const afterReclaim = await readControl();
    assert.equal(afterReclaim.revision, beforeStale.revision + 1);
    assert.equal(afterReclaim.owner, null);
    const reclaimed = await db.prepare("SELECT fetched_at FROM space_weather_alerts_feed WHERE feed='xray'").first();
    assert.equal(reclaimed.fetched_at, later(14_460).getTime() / 1000);

    const redirects = [];
    await pollSpaceWeatherAlerts(db, later(15_000), async (input, init) => {
      const feed = Object.keys(bodies).find((key) => spaceWeatherAlertFeedUrls[key] === String(input));
      assert.ok(feed, String(input));
      assert.equal(init?.redirect, 'manual');
      redirects.push(feed);
      return new Response(null, {
        status: 302,
        headers: { Location: 'https://redirect.example.invalid/noaa-feed' },
      });
    });
    assert.deepEqual(redirects.sort(), Object.keys(bodies).sort());
    const refused = await db.prepare('SELECT feed, reason FROM space_weather_alerts_feed ORDER BY feed').all();
    assert.equal(refused.results.length, Object.keys(bodies).length);
    assert.ok(refused.results.every((row) => row.reason === 'http'));
  } finally {
    await runtime.dispose();
  }
});
