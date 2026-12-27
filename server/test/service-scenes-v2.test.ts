import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { readFileSync } from 'node:fs';
import { handle, hashToken, type Env } from '../src/index.ts';
import { cachedJourneyMap } from '../src/map-cache.ts';
import { planJourneyMapAtLocation } from '../src/providers/journey-map.ts';
import { fetchJourneyElevation } from '../src/providers/journey.ts';
import { normalizeMyInfra, type MyInfraConfig } from '../src/providers/my-infra.ts';
import { withSiftoCostHistory, pruneSiftoCostHistory } from '../src/sifto-cost-history.ts';
import { fetchSiftoCostRollup } from '../src/providers/sifto-cost.ts';

const NOW = new Date('2026-12-26T10:00:00Z');
const deviceToken = 'a'.repeat(43);
const devices = await hashToken(deviceToken);

function request(scene: string, version = 2, authorized = true) {
  return new Request(`https://example.com/v${version}/pixovue/scenes/${scene}`,
    authorized ? { headers: { Authorization: `Bearer ${deviceToken}` } } : undefined);
}

function scopedDb(): D1Database {
  const db = new DatabaseSync(':memory:');
  for (const file of ['0002_geologkit_oauth.sql', '0003_journey_maps.sql', '0017_scene_scoped_cache.sql', '0023_sifto_cost_observations.sql']) {
    db.exec(readFileSync(new URL(`../migrations/${file}`, import.meta.url), 'utf8'));
  }
  return { prepare(sql: string) {
    return { bind(...args: (SQLInputValue | ArrayBuffer)[]) {
      const stmt = db.prepare(sql);
      const values = args.map(x => x instanceof ArrayBuffer ? new Uint8Array(x) : x);
      return { async first() { return stmt.get(...values) ?? null; }, async all() { return { results: stmt.all(...values) }; }, async run() {
        return { meta: { changes: Number(stmt.run(...values).changes) } };
      } };
    } };
  } } as unknown as D1Database;
}

const online = () => ({ PIXOVUE_DEVICE_TOKEN_HASHES: devices, DB: scopedDb() });

test('V2 private cost and v1 use one strict, tenant-scoped summary', async () => {
  const env = { ...online(), SIFTO_COST_READ_TOKEN: 'pxv_' + 'x'.repeat(43) };
  let calls = 0;
  const api = (async () => {
    calls++;
    return Response.json({
      as_of: NOW.toISOString(), as_of_jst: '2026-12-26',
      today: { period_jst: '2026-12-26', estimated_cost_usd: 0.001, usage_calls: 0, articles_created: 0, articles_summarized: 310,
        quality_evaluations: [{ evaluations: 500, accepted: 462, kind: 'quality', model: 'judge' }] },
      month: { period_jst: '2026-12', estimated_cost_usd: 1.3, usage_calls: 183, articles_summarized: 4821 },
    });
  }) as typeof fetch;
  const v1 = await (await handle(request('cost', 1), env, NOW, api)).json() as { payload: unknown };
  assert.deepEqual(v1.payload, { date: '2026-12-26', month: '2026-12', todayUsd: 0.001, monthUsd: 1.3, todayCalls: 0, monthCalls: 183 });
  const v2 = await (await handle(request('cost'), env, NOW, api)).json() as { payload: {
    version: number; articles: { todayCreated: number; todaySummarized: number; monthSummarized: number };
    evaluation: { today: number; acceptedToday: number };
  } };
  assert.equal(v2.payload.version, 2);
  assert.equal(v2.payload.articles.todayCreated, 0);
  assert.equal(v2.payload.articles.todaySummarized, 310);
  assert.equal(v2.payload.articles.monthSummarized, 4821);
  assert.equal(v2.payload.evaluation.today, 500);
  assert.equal(v2.payload.evaluation.acceptedToday, 462);
  assert.equal(calls, 1);
  await handle(request('cost'), { ...env, SIFTO_COST_READ_TOKEN: 'pxv_' + 'y'.repeat(43) }, NOW, api);
  assert.equal(calls, 2);
});

test('V2 journey shares trip rollup and reuses the six completed days', async () => {
  const env: Env = { ...online(), GEOLOGKIT_ENABLED: 'true', GEOLOGKIT_DEVICE_ID: 'test-device',
    GEOLOGKIT_CLIENT_ID: 'test-client', GEOLOGKIT_REFRESH_TOKEN: 'r'.repeat(43), GEOLOGKIT_TOKEN_SEAL_KEY: 'A'.repeat(43) };
  const calls: string[] = [];
  const api = (async (url, init) => {
    if (String(url).endsWith('/oauth/token')) return Response.json({ token_type: 'bearer',
      access_token: 'a'.repeat(43), refresh_token: 'b'.repeat(43), expires_in: 3600, scope: 'geologkit:read' });
    const { params } = JSON.parse(String(init?.body));
    calls.push(params.name);
    const data = params.name === 'get_device_status'
      ? { battery_pct: 0, charging_state: 'charging', last_location_at: NOW.toISOString(), location_source: 'gnss' }
      : { distance_m: 328_400, moving_seconds: 18_720, stopped_seconds: null, average_speed_mps: 17.56, valid_points: 500 };
    return Response.json({ result: { structuredContent: { device_id: 'test-device',
      period: { from: params.arguments.from, to: params.arguments.to }, data } } });
  }) as typeof fetch;
  const v1 = await (await handle(request('journey', 1), env, NOW, api)).json() as { payload: unknown };
  assert.deepEqual(v1.payload, { date: '2026-12-26', distanceKm: 328.4 });
  const plain = await (await handle(request('journey'), env, NOW, api)).json() as { payload: { extras: Record<string, unknown> } };
  assert.equal(plain.payload.extras.distanceStatus, 'measured');
  assert.equal(plain.payload.extras.movingSeconds, 18_720);
  assert.equal(plain.payload.extras.days, undefined);
  assert.equal(plain.payload.extras.logger, undefined);
  assert.deepEqual(calls, ['get_trip_summary']);
  const extras = await (await handle(request('journey?extras=1'), env, NOW, api)).json() as { payload: { extras: Record<string, any> } };
  assert.equal(extras.payload.extras.movingSeconds, 18_720);
  assert.equal(extras.payload.extras.stoppedSeconds, null);
  assert.equal(extras.payload.extras.logger.batteryPct, 0);
  assert.equal(extras.payload.extras.logger.lastLocationAt, null);
  assert.equal(extras.payload.extras.days.length, 7);
  assert.equal(calls.filter(name => name === 'get_trip_summary').length, 7);
  await handle(request('journey?extras=1'), env, new Date(NOW.getTime() + 901_000), api);
  assert.equal(calls.filter(name => name === 'get_trip_summary').length, 8);
});

test('V2 elevation requires consent, bounds queries, strips coordinates and separates altitude bases', async () => {
  const env = { GEOLOGKIT_ACCESS_TOKEN: 'token', GEOLOGKIT_DEVICE_ID: 'test-device' };
  let reads = 0;
  const api = (async (_url, init) => {
    reads++;
    const { params } = JSON.parse(String(init?.body));
    assert.equal(params.arguments.max_points, 96);
    return Response.json({ result: { structuredContent: { device_id: 'test-device',
      period: { from: params.arguments.from, to: params.arguments.to },
      data: {
        points: [
          { observed_at: '2026-12-26T09:55:00Z', altitude_m: -16, altitude_reference: 'ellipsoid', lat: 12.345678, lon: 23.4567 },
          { observed_at: '2026-12-26T09:55:30Z', altitude_m: 80, altitude_reference: 'orthometric' },
          { observed_at: '2026-12-26T09:56:00Z', altitude_m: null, altitude_reference: 'orthometric' },
          { observed_at: '2026-12-26T09:57:00Z', altitude_m: 35, altitude_reference: 'orthometric' },
          { observed_at: '2026-12-26T10:01:00Z', altitude_m: 9999, altitude_reference: 'orthometric' },
        ],
      } } } });
  }) as typeof fetch;
  const denied = await fetchJourneyElevation(env, NOW, '2026-12-26', api);
  assert.equal(denied?.payload?.consent, 'not_granted');
  assert.equal(reads, 0);
  const data = await fetchJourneyElevation({ ...env, GEOLOGKIT_LOCATION_CONSENT: 'true' }, NOW, '2026-12-26', api);
  assert.deepEqual(data?.payload?.highestAltitudeM, { ellipsoid: -16, orthometric: 80, terrain: null });
  assert.deepEqual(data?.payload?.points.map(p => p.breakBefore), [true, true, true, true]);
  assert.doesNotMatch(JSON.stringify(data), /lat":|lon":|12\.345678|test-device/);
});

test('V2 own services require distinct delay/recovery reports and drop expired data', () => {
  const config: MyInfraConfig = { id: 'sifto', name: 'Sifto', expectedSeconds: 600, ttlSeconds: 900 };
  const observedAt = '2026-12-26T09:59:00Z';
  const current = (lagSeconds: number, checkedAt = observedAt, availability = 'ok') =>
    ({ checkedAt, availability, lagSeconds });
  const first = normalizeMyInfra(config, current(1000), null, NOW);
  assert.equal(first.service.state, 'unknown');
  assert.equal(normalizeMyInfra(config, current(1000), first, NOW).service.state, 'unknown');
  const second = normalizeMyInfra(config, current(1001, NOW.toISOString()), first, NOW);
  assert.equal(second.service.state, 'degraded');
  const next = new Date(NOW.getTime() + 300_000);
  const recovering = normalizeMyInfra(config, current(2, next.toISOString()), second, next);
  assert.equal(recovering.service.state, 'degraded');
  const recoveredAt = new Date(next.getTime() + 300_000);
  assert.equal(normalizeMyInfra(config, current(0, recoveredAt.toISOString()), recovering, recoveredAt).service.state, 'ok');
  assert.equal(normalizeMyInfra(config, current(0, observedAt, 'outage'), null, NOW).service.state, 'outage');
  assert.equal(normalizeMyInfra(config, current(0), second, new Date(NOW.getTime() + 900_000)).service.state, 'unknown');
});

test('V2 fixtures require device auth and reject unexpected query strings', async () => {
  const env = { MODE: 'fixture', PIXOVUE_DEVICE_TOKEN_HASHES: devices };
  for (const scene of ['journey', 'cost', 'journey_elevation', 'my_infra']) {
    assert.equal((await handle(request(scene, 2, false), env, NOW)).status, 401);
    const fixture = await handle(request(scene), env, NOW);
    assert.equal(fixture.status, 200);
    assert.equal(((await fixture.json()) as { payload: { version: number } }).payload.version, 2);
    assert.equal((await handle(request(scene + '?unexpected=1'), env, NOW)).status, 400);
  }
});

test('journey maps require a fresh scoped reference and cannot survive consent or device changes', async () => {
  const env: Env = { ...online(), GEOLOGKIT_ENABLED: 'true', GEOLOGKIT_DEVICE_ID: 'test-device',
    GEOLOGKIT_CLIENT_ID: 'test-client', GEOLOGKIT_REFRESH_TOKEN: 'r'.repeat(43), GEOLOGKIT_TOKEN_SEAL_KEY: 'A'.repeat(43),
    GEOLOGKIT_LOCATION_CONSENT: 'true', GEOLOGKIT_MAP_ENABLED: 'true', GEOLOGKIT_CONSENT_GENERATION: 'initial' };
  const lat = 35.17, lon = 136.9;
  const plan = planJourneyMapAtLocation(lat, lon);
  assert.ok(plan);
  const png = new Uint8Array(33);
  const header = new DataView(png.buffer);
  [0x89504e47, 0x0d0a1a0a, 13, 0x49484452, 512, 512].forEach((value, i) => header.setUint32(i * 4, value));
  const map = await cachedJourneyMap(env.DB!, plan.areaKey, NOW, async () => png);
  assert.ok(map);
  const api = (async (url, init) => {
    if (String(url).endsWith('/oauth/token')) return Response.json({ token_type: 'bearer',
      access_token: 'a'.repeat(43), refresh_token: 'b'.repeat(43), expires_in: 3600, scope: 'geologkit:location geologkit:read' });
    if (String(url).startsWith('https://geoapi.heartrails.com/')) return Response.json({ response: { location: [] } });
    const { params } = JSON.parse(String(init?.body));
    const data = params.name === 'get_trip_summary' ? { distance_m: 0, valid_points: 0 }
      : params.name === 'get_location_history' ? []
      : { status: 'ok', lat, lon, accuracy_m: 5, observed_at: '2026-12-26T09:55:00Z' };
    return Response.json({ result: { structuredContent: { device_id: 'test-device', next_cursor: null, has_more: false,
      period: { from: params.arguments.from, to: params.arguments.to }, data } } });
  }) as typeof fetch;
  const imageRequest = new Request(`https://example.com/v1/pixovue/journey/map/${map.id}`, {
    headers: { Authorization: `Bearer ${deviceToken}` },
  });
  assert.equal((await handle(imageRequest, env, NOW, api)).status, 404);
  assert.equal((await handle(request('journey'), env, NOW, api)).status, 200);
  const image = await handle(imageRequest, env, NOW, api);
  assert.equal(image.status, 200);
  assert.deepEqual(new Uint8Array(await image.arrayBuffer()), png);
  assert.equal((await handle(imageRequest, { ...env, GEOLOGKIT_LOCATION_CONSENT: 'false' }, NOW, api)).status, 404);
  assert.equal((await handle(imageRequest, { ...env, GEOLOGKIT_CONSENT_GENERATION: 'changed' }, NOW, api)).status, 404);
  assert.equal((await handle(imageRequest, { ...env, GEOLOGKIT_DEVICE_ID: 'changed' }, NOW, api)).status, 404);
  assert.equal((await handle(imageRequest, env, new Date(NOW.getTime() + 900_000), api)).status, 404);
});

test('my services isolates failures and coalesces authorized sources across devices', async () => {
  const calls: string[] = [];
  const env: Env = { ...online(), PIXOVUE_MY_INFRA_ENABLED: 'true', PIXOVUE_MY_INFRA_SOURCES: 'sifto,trendivis,linkrovia,https://evil.invalid',
    PIXOVUE_MY_INFRA_CONSENT_GENERATION: 'first',
    MY_INFRA_MONITOR: { fetch: async (target: string) => {
      calls.push(target);
      const service = target.split('/').at(-1);
      if (service === 'sifto') return Response.json({ checkedAt: NOW.toISOString(), availability: 'outage', url: 'https://private.example' });
      if (service === 'trendivis') return Response.json({ checkedAt: NOW.toISOString(), scheduled: false });
      return new Response('failure', { status: 503, headers: { 'Retry-After': '600' } });
    } } as unknown as Env['MY_INFRA_MONITOR'] };
  const get = (config: Env = env) => handle(request('my_infra'), config, NOW);
  const first = await get();
  const body = await first.text();
  assert.doesNotMatch(body, /private\.example|evil\.invalid/);
  const { payload, expiresAt } = JSON.parse(body);
  assert.equal(Date.parse(expiresAt) - NOW.getTime(), 300_000,
    'an offline source must not expire another service before the next five-minute poll');
  assert.equal(payload.attention, 1);
  assert.equal(payload.unknown, 1);
  assert.equal(payload.total, 2);
  assert.equal(payload.complete, false);
  assert.equal(calls.length, 3);
  await get();
  assert.equal(calls.length, 3);
  await get({ ...env, PIXOVUE_MY_INFRA_ENABLED: 'false' });
  assert.equal(calls.length, 3);
  await get({ ...env, PIXOVUE_MY_INFRA_CONSENT_GENERATION: 'second' });
  assert.equal(calls.length, 6);
});


test('cost history keeps latest observations isolated by token and never marks them complete', async () => {
  const env = { ...online(), SIFTO_COST_READ_TOKEN: 'pxv_' + 'x'.repeat(43) };
  let usd = 1;
  const api = (async () => {
    const date = current.toISOString().slice(0,10);
    return Response.json({ as_of: current.toISOString(), as_of_jst: date,
      today: { period_jst:date, estimated_cost_usd:usd, usage_calls:5 },
      month: { period_jst:date.slice(0,7), estimated_cost_usd:usd, usage_calls:5 } });
  }) as typeof fetch;
  let current = new Date('2026-12-25T10:00:00Z');
  await handle(request('cost'),env,current,api);
  current = new Date('2026-12-25T11:00:00Z'); usd=2;
  await handle(request('cost'),env,current,api);
  current = new Date('2026-12-26T10:00:00Z'); usd=3;
  const body = await (await handle(request('cost'),env,current,api)).json() as {payload:{days:Array<{date:string;usd:number;complete:boolean}>}};
  assert.deepEqual(body.payload.days,[{date:'2026-12-25',usd:2,calls:5,complete:false,source:'observation'}]);
  const other = await (await handle(request('cost'),{...env,SIFTO_COST_READ_TOKEN:'pxv_'+'y'.repeat(43)},current,api)).json() as {payload:{days:unknown[]}};
  assert.deepEqual(other.payload.days,[]);
});


test('cost history rejects older overwrites, retains authoritative data and expires while disabled', async () => {
  const db = scopedDb();
  const read = async (time:string, usd:number) => {
    const now = new Date(time); const date = time.slice(0,10);
    const response = {as_of:time, as_of_jst:date, today:{period_jst:date,estimated_cost_usd:usd,usage_calls:1}, month:{period_jst:date.slice(0,7),estimated_cost_usd:usd,usage_calls:1}};
    return (await fetchSiftoCostRollup({SIFTO_COST_READ_TOKEN:'pxv_'+'x'.repeat(43)},now,(async()=>Response.json(response)) as typeof fetch))!;
  };
  await withSiftoCostHistory(db,'scope',await read('2026-12-25T11:00:00Z',2));
  await withSiftoCostHistory(db,'scope',await read('2026-12-25T10:00:00Z',1));
  const today = await read('2026-12-26T10:00:00Z',3);
  const got = await withSiftoCostHistory(db,'scope',today);
  assert.equal(got.payload?.days[0]?.usd,2);
  const authoritative = {...today,payload:{...today.payload!,days:[{date:'2026-12-25',usd:9,calls:2,complete:true}]}};
  assert.equal((await withSiftoCostHistory(db,'scope',authoritative)).payload?.days[0]?.usd,9);
  await pruneSiftoCostHistory(db,new Date('2027-01-10T10:00:00Z'));
  const late = await withSiftoCostHistory(db,'scope',await read('2027-01-10T10:00:00Z',4));
  assert.deepEqual(late.payload?.days,[]);
});
