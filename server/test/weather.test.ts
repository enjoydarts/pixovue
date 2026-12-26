import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync } from 'node:fs';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { handle, hashToken, type Env } from '../src/index.ts';
import { fetchWeather, projectWeatherV2, type WeatherPayloadV2 } from '../src/providers/weather.ts';
import { dailyOutdoorFromWeather, type OutdoorV2Payload } from '../src/providers/daily-outdoor.ts';
import type { DailyOutdoorPayload } from '../src/providers/daily-life-contract.ts';
import { SourceError, type Envelope } from '../src/types.ts';

const now = new Date('2026-12-20T10:20:00Z');
const env = { VISTINK_LOCATION_ORIGIN: 'https://location.example', VISTINK_AMBIENT_READ_TOKEN: 'test-only' };
const position = { latitude: 35.6789, longitude: 139.7654, observedAt: '2026-12-20T10:00:00Z' };
const local = (offset: number) => new Date(now.getTime() + 9 * 3600000 + offset * 3600000).toISOString().slice(0, 13) + ':00';
function sample() {
  const current = { time: '2026-12-20T19:15', temperature_2m: 11.2, relative_humidity_2m: 60 as number | null,
    apparent_temperature: 9, precipitation: 0, weather_code: 3, pressure_msl: 1013,
    wind_speed_10m: 2.34, wind_direction_10m: 315 as number | null, wind_gusts_10m: 5.3,uv_index:1.2 };
  const hourly = { time: Array.from({length:8}, (_,i) => local(i)), temperature_2m: Array(8).fill(10),
    relative_humidity_2m: Array(8).fill(60), precipitation_probability: Array(8).fill(20), weather_code: Array(8).fill(61), wind_speed_10m: Array(8).fill(2.34),
    apparent_temperature:Array(8).fill(8),wind_gusts_10m:Array(8).fill(5.3),uv_index:Array(8).fill(2.1) };
  const daily = { time: Array.from({length:5}, (_,i) => local(i*24).slice(0,10)), temperature_2m_min: Array(5).fill(3),
    temperature_2m_max: Array(5).fill(13), weather_code: Array(5).fill(2), precipitation_probability_max: Array(5).fill(30), wind_speed_10m_max: Array(5).fill(4.56),uv_index_max:Array(5).fill(5.7) };
  return {utc_offset_seconds:32400,current,hourly,daily,
    current_units:{time:'iso8601',temperature_2m:'°C',relative_humidity_2m:'%',apparent_temperature:'°C',precipitation:'mm',weather_code:'wmo code',pressure_msl:'hPa',wind_speed_10m:'m/s',wind_direction_10m:'°',wind_gusts_10m:'m/s',uv_index:'index'},
    hourly_units:{time:'iso8601',temperature_2m:'°C',relative_humidity_2m:'%',precipitation_probability:'%',weather_code:'wmo code',wind_speed_10m:'m/s',apparent_temperature:'°C',wind_gusts_10m:'m/s',uv_index:'index'},
    daily_units:{time:'iso8601',temperature_2m_min:'°C',temperature_2m_max:'°C',weather_code:'wmo code',precipitation_probability_max:'%',wind_speed_10m_max:'m/s',uv_index_max:'index'}};
}
const json = (v:unknown) => new Response(JSON.stringify(v), {headers:{'Content-Type':'application/json'}});
const hour = 3600_000;
const weather2 = '/v2/pixovue/scenes/weather';
const weather1 = '/v1/pixovue/scenes/weather';
const outdoor2 = '/v2/pixovue/scenes/outdoor_conditions';
const outdoor1 = '/v1/pixovue/scenes/outdoor_conditions';
const token = 'W'.repeat(43);
const request = (path: string, authenticated = true) => new Request(`https://pixovue.example${path}`, {
  headers: authenticated ? { Authorization: `Bearer ${token}` } : {},
});

function database() {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0001_cache.sql', import.meta.url), 'utf8'));
  sqlite.exec(readFileSync(new URL('../migrations/0017_scene_scoped_cache.sql', import.meta.url), 'utf8'));
  const db = { prepare(sql: string) {
    const statement = sqlite.prepare(sql);
    return { bind(...args: SQLInputValue[]) { return {
      first: async () => statement.get(...args) ?? null,
      run: async () => ({ meta: { changes: Number(statement.run(...args).changes) } }),
    }; } };
  } } as unknown as D1Database;
  return { db, sqlite };
}

function extendedSample() {
  const raw = sample();
  const hourly = Object.fromEntries(Object.entries(raw.hourly).map(([key, values]) => [key,
    Array.from({ length: 168 }, (_, i) => key === 'time' ? local(i - 19) : values[0])])) as typeof raw.hourly;
  const daily = Object.fromEntries(Object.entries(raw.daily).map(([key, values]) => [key,
    Array.from({ length: 7 }, (_, i) => key === 'time' ? local(i * 24).slice(0, 10) : values[0])])) as typeof raw.daily;
  return { ...raw, hourly: { ...hourly, is_day: Array.from({ length: 168 }, (_, i) => [0, 1][i % 2]) },
    hourly_units: { ...raw.hourly_units, is_day: '' }, daily };
}

function upstream(weather: unknown): typeof fetch {
  return async input => {
    const host = new URL(String(input)).hostname;
    if (host === 'location.example') return json(position);
    if (host === 'api.open-meteo.com') return json(weather);
    return json({ response: { location: [{ prefecture: '合成県', city: '合成市' }] } });
  };
}
test('independent weather uses rounded authorized location, JST forecasts, precise metric conversion and sanitized payload', async () => {
  const result = await fetchWeather(env, now, async (input, init) => {
    const url = new URL(String(input));
    if (url.hostname === 'location.example') {
      assert.equal(new Headers(init?.headers).get('authorization'), 'Bearer test-only');
      return json(position);
    }
    assert.equal(new Headers(init?.headers).get('authorization'), null);
    if (url.hostname === 'api.open-meteo.com') {
      assert.equal(url.searchParams.get('latitude'), '35.68');
      assert.equal(url.searchParams.get('longitude'), '139.77');
      assert.equal(url.searchParams.get('timezone'), 'Asia/Tokyo');
      assert.equal(url.searchParams.get('wind_speed_unit'), 'ms');
      return json(sample());
    }
    assert.equal(url.hostname, 'geoapi.heartrails.com');
    return json({response:{location:[{prefecture:'東京都',city:'千代田区',town:'secret'}]}});
  });
  assert.equal(result?.status, 'ok');
  assert.equal(result?.observedAt, '2026-12-20T10:15:00Z');
  assert.equal(result?.expiresAt, '2026-12-20T10:50:00Z');
  assert.equal(result?.payload?.location.label, '東京都千代田区周辺');
  assert.equal(result?.payload?.hourly.length, 8);
  assert.equal(result?.payload?.daily.length, 5);
  assert.equal(result?.payload?.metrics.current?.wind_mps_x10, 23);
  assert.equal(result?.payload?.metrics.hourly[0]?.wind_mps_x10, 23);
  assert.equal(result?.payload?.metrics.daily[0]?.max_wind_mps_x10, 46);
  assert.equal(result?.payload?.outdoor?.hourly.length,8);
  assert.equal(result?.payload?.home?.hourly[0]?.is_day,null);
  assert.equal(result?.payload?.outdoor?.currentUvIndex,1.2);
  assert.equal(result?.payload?.outdoor?.dailyUvMax[0]?.uvIndexMax,5.7);
  const outdoor=result&&dailyOutdoorFromWeather(result,now);
  assert.equal(outdoor?.payload?.weather.current?.uvIndex,1.2);
  assert.equal(outdoor?.payload?.weather.current?.precipitationPct,20);
  assert.doesNotMatch(JSON.stringify(result), /35\.6789|139\.7654|secret|test-only/);
});
test('weather requires fresh valid location, valid units and current forecast timestamp', async () => {
  const bad = sample(); bad.current_units.wind_speed_10m = 'km/h';
  const fetcher: typeof fetch = async input => new URL(String(input)).hostname === 'location.example' ? json(position) : json(bad);
  assert.equal(await fetchWeather(env, now, fetcher), null);
  let calls = 0;
  assert.equal(await fetchWeather(env, now, async () => {calls++;return json({...position,observedAt:'2026-12-18T00:00:00Z'});}),null);
  assert.equal(calls, 1);
  assert.equal(await fetchWeather({}, now, async () => {throw Error('must not fetch');}),null);
  const future = sample(); future.current.time = '2026-12-20T19:30';
  assert.equal(await fetchWeather(env, now, async input => new URL(String(input)).hostname === 'location.example' ? json(position) : json(future)),null);
});
test('weather accepts Open-Meteo blank units only for dimensionless UV indices', async () => {
  const dimensionless = sample();
  dimensionless.current_units.uv_index = '';
  dimensionless.hourly_units.uv_index = '';
  dimensionless.daily_units.uv_index_max = '';
  const result = await fetchWeather(env, now, async input =>
    new URL(String(input)).hostname === 'location.example' ? json(position) : json(dimensionless));
  assert.equal(result?.status, 'ok');
  assert.equal(result?.payload?.outdoor?.currentUvIndex, 1.2);

  const invalid = sample();
  invalid.current_units.temperature_2m = '';
  assert.equal(await fetchWeather(env, now, async input =>
    new URL(String(input)).hostname === 'location.example' ? json(position) : json(invalid)), null);
});
test('retains weather with missing locality and partial observations, propagates rate limit', async () => {
  const partial = sample(); partial.hourly.temperature_2m[0] = null;
  const result = await fetchWeather(env, now, async input => {
    const host = new URL(String(input)).hostname;
    return host === 'location.example' ? json(position) : host === 'api.open-meteo.com' ? json(partial) : new Response('',{status:503});
  });
  assert.equal(result?.status, 'partial');
  assert.equal(result?.payload?.location.label, null);
  assert.equal(result?.payload?.hourly.length, 7);
  await assert.rejects(fetchWeather(env,now,async input => new URL(String(input)).hostname === 'location.example' ? json(position) : new Response('',{status:429,headers:{'Retry-After':'120'}})), (error:unknown) => error instanceof SourceError && error.status===429 && error.retryAfter===120);
});

test('v2 weather preserves zeros, partial model fields, day/night, and independently selected windows', async () => {
  const raw = extendedSample();
  raw.current.relative_humidity_2m = null;
  raw.current.wind_direction_10m = null;
  raw.hourly.temperature_2m[20] = -12;
  raw.hourly.precipitation_probability[20] = 0;
  raw.hourly.weather_code[20] = null;
  raw.hourly.temperature_2m[21] = null;
  raw.hourly.precipitation_probability[21] = 80;
  raw.daily.temperature_2m_min[0] = null;
  raw.daily.precipitation_probability_max[0] = 90;
  const data = await fetchWeather(env, now, upstream(raw));
  assert.ok(data);
  assert.equal(data.payload?.current, null);
  assert.equal(data.payload?.hourly.length, 6);
  assert.equal(data.payload?.daily.length, 4);
  const v2 = projectWeatherV2(data, now);
  assert.equal(v2.payload?.version, 2);
  assert.equal(v2.status, 'partial');
  assert.equal(v2.observedAt, '2026-12-20T10:15:00Z');
  assert.equal(v2.payload?.location.observed_at, position.observedAt);
  assert.deepEqual(v2.payload?.current, { temperature_c: 11, humidity_pct: null, weather_code: 3 });
  assert.equal(v2.payload?.metrics.current?.wind_direction_deg, null);
  assert.deepEqual(v2.payload?.hourly[0], { time: '2026-12-20T20:00', temperature_c: -12, precipitation_pct: 0, weather_code: null, is_day: false });
  assert.equal(v2.payload?.hourly[1]?.precipitation_pct, 80);
  assert.equal(v2.payload?.hourly[1]?.is_day, true);
  assert.equal(v2.payload?.hourly.at(-1)?.time, '2026-12-21T07:00');
  assert.equal(v2.payload?.daily[0]?.min_c, null);
  assert.equal(v2.payload?.daily[0]?.max_c, 13);
  assert.equal(v2.payload?.daily[0]?.precipitation_pct, 90);
  assert.equal(v2.payload?.daily.length, 7);
  const outdoor = dailyOutdoorFromWeather(data, now, true);
  assert.equal(outdoor?.payload?.weather.current?.apparentTemperatureC, 9);
  assert.equal(outdoor?.payload?.weather.current?.humidityPct, null);
  assert.equal(outdoor?.payload?.weather.hourly.length, 24);
  assert.equal(outdoor?.payload?.weather.dailyUvMax.length, 5);
  assert.ok(Math.abs(outdoor!.payload!.weather.hourly[0]!.windKmh! / 3.6 - 2.3) < 1e-10);
  assert.ok(Buffer.byteLength(JSON.stringify(data)) < 30_000);
});

test('weather provider rejects overflow, misordered/duplicate times and mismatched units', async () => {
  const overflow = extendedSample();
  for (const values of Object.values(overflow.hourly)) values.push(values[0]!);
  assert.equal(await fetchWeather(env, now, upstream(overflow)), null);
  const duplicate = extendedSample();
  duplicate.hourly.time[70] = duplicate.hourly.time[69]!;
  assert.equal(await fetchWeather(env, now, upstream(duplicate)), null);
  const invalidDate = extendedSample();
  invalidDate.daily.time[2] = '2026-02-30';
  assert.equal(await fetchWeather(env, now, upstream(invalidDate)), null);
  const badDaylightUnit = extendedSample();
  badDaylightUnit.hourly_units.is_day = 'hPa';
  assert.equal(await fetchWeather(env, now, upstream(badDaylightUnit)), null);
});

test('v1/v2 routes share a refresh, retain strict v1 members and pin weather and outdoor to the same fix', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token), PIXOVUE_DAILY_OUTDOOR_ENABLED: 'true' };
  let latest = position;
  let calls = 0;
  const provider = upstream(extendedSample());
  const fetcher: typeof fetch = async input => {
    const host = new URL(String(input)).hostname;
    if (host === 'location.example') return json(latest);
    if (host === 'api.open-meteo.com') {
      calls++;
      assert.equal(new URL(String(input)).searchParams.get('forecast_days'), '7');
    }
    return provider(input);
  };
  const first = await handle(request(weather2), cfg, now, fetcher);
  const v2 = await first.json() as { payload: WeatherPayloadV2 };
  assert.equal(v2.payload.hourly.length, 12);
  assert.equal(v2.payload.daily.length, 7);
  const legacy = await (await handle(request('/v1/weather'), cfg, now, fetcher)).json();
  assert.deepEqual(Object.keys(legacy).sort(), ['current', 'daily', 'hourly', 'jma', 'location', 'metrics', 'status', 'version']);
  assert.deepEqual(Object.keys(legacy.hourly[0]).sort(), ['precipitation_pct', 'temperature_c', 'time', 'weather_code']);
  assert.equal(legacy.hourly.length, 8);
  assert.equal(legacy.daily.length, 5);
  const v1 = await (await handle(request(weather1), cfg, now, fetcher)).json();
  assert.deepEqual(legacy, v1.payload);
  const outdoor = await (await handle(request(outdoor2), cfg, now, fetcher)).json();
  assert.equal(outdoor.payload.version, 2);
  assert.deepEqual(outdoor.payload.location, legacy.location);
  assert.equal('site_id' in outdoor.payload.location, false);
  const outdoorLegacy = await (await handle(request(outdoor1), cfg, now, fetcher)).json();
  assert.equal(outdoorLegacy.payload.version, 1);
  assert.equal('location' in outdoorLegacy.payload, false);

  const nextHour = new Date('2026-12-20T11:00:00Z');
  latest = { ...position, observedAt: '2026-12-20T10:48:00Z' };
  // Keep the row under its existing lease across the hour boundary to exercise projection.
  sqlite.prepare('UPDATE scene_cache SET expires_at=?').run(Math.floor(nextHour.getTime() / 1000) + 30);
  const rolled = await (await handle(request(weather2), cfg, nextHour, fetcher)).json();
  assert.equal(rolled.payload.hourly[0].time, '2026-12-20T21:00');
  assert.equal(rolled.payload.location.observed_at, position.observedAt);

  latest = { ...latest, latitude: position.latitude + 1 };
  assert.equal((await (await handle(request(weather2), cfg, nextHour, fetcher)).json()).status, 'unavailable');
  assert.equal((await (await handle(request(outdoor2), cfg, nextHour, fetcher)).json()).status, 'unavailable');
  latest = position;
  const switched = { ...cfg, VISTINK_AMBIENT_READ_TOKEN: 'test-only-replacement' };
  assert.equal((await (await handle(request(weather2), switched, now, fetcher)).json()).status, 'unavailable');
  const revoked = { ...cfg, PIXOVUE_LOCATION_SOURCE: 'geologkit', GEOLOGKIT_LOCATION_CONSENT: 'false' };
  assert.equal((await (await handle(request(weather2), revoked, now, () => { throw Error('consent revoked'); })).json()).status, 'unavailable');
  assert.equal(calls, 1);
});

test('only authenticated v2 weather and outdoor advertise a scoped forecast retry', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token), PIXOVUE_DAILY_OUTDOOR_ENABLED: 'true' };
  const movedAt = new Date('2026-12-20T10:49:15Z');
  let latest = position;
  let forecastCalls = 0;
  const provider = upstream(extendedSample());
  const fetcher: typeof fetch = input => {
    const host = new URL(String(input)).hostname;
    if (host === 'location.example') return Promise.resolve(json(latest));
    if (host === 'api.open-meteo.com') forecastCalls++;
    return provider(input);
  };
  for (const path of [weather2, outdoor2]) {
    const initial = await handle(request(path), cfg, now, fetcher);
    assert.equal(initial.headers.get('Retry-After'), null);
    const data = await initial.json();
    assert.equal(data.status, 'ok');
    if (path === weather2) assert.match(data.payload.location.site_id, /^[a-f0-9]{16}$/);
  }
  const { json: savedJson } = sqlite.prepare('SELECT json FROM scene_cache WHERE scene=?').get('weather')!;
  const { scope } = JSON.parse(savedJson as string).payload;
  assert.ok(scope);
  latest = { ...position, latitude: 36.6789, longitude: 140.7654, observedAt: movedAt.toISOString() };

  for (const path of [weather2, outdoor2, weather1, outdoor1, '/v1/weather']) {
    const response = await handle(request(path), cfg, movedAt, fetcher);
    const body = await response.text();
    const legacy = path === '/v1/weather';
    assert.equal(response.status, legacy ? 503 : 200);
    assert.equal(response.headers.get('Retry-After'), path.startsWith('/v2/') ? '45' : null);
    if (legacy) {
      assert.deepEqual(JSON.parse(body), { error: 'upstream_unavailable' });
    } else {
      const data = JSON.parse(body);
      assert.equal(data.status, 'unavailable');
      assert.equal(data.payload, null);
    }
    for (const secret of [scope, 'site_id', '35.68', '139.77', '36.68', '140.77', '合成市']) {
      assert.equal(body.includes(secret), false);
    }
  }

  let unexpectedCalls = 0;
  const never: typeof fetch = () => {
    unexpectedCalls++;
    throw Error('unexpected provider call');
  };
  for (const path of [weather2, outdoor2]) {
    const denied = await handle(request(path, false), cfg, movedAt, never);
    assert.equal(denied.status, 401);
    assert.equal(denied.headers.get('Retry-After'), null);
    const badQuery = await handle(request(path + '?unexpected=1'), cfg, movedAt, never);
    assert.equal(badQuery.status, 400);
    assert.equal(badQuery.headers.get('Retry-After'), null);
    for (const [config, get] of [
      [{ ...cfg, PIXOVUE_LOCATION_SOURCE: 'geologkit', GEOLOGKIT_LOCATION_CONSENT: 'false' }, never],
      [cfg, async () => { throw Error('location provider unavailable'); }],
      [cfg, async () => json({ ...latest, latitude: 91 })],
    ] as const) {
      const response = await handle(request(path), config, movedAt, get);
      assert.equal(response.headers.get('Retry-After'), null);
      assert.equal((await response.json()).status, 'unavailable');
    }
  }
  const disabled = await handle(request(outdoor2), { ...cfg, PIXOVUE_DAILY_OUTDOOR_ENABLED: 'false' }, movedAt, never);
  assert.equal(disabled.headers.get('Retry-After'), null);
  assert.equal((await disabled.json()).status, 'unavailable');
  latest = position;
  const newAuthority = { ...cfg, VISTINK_AMBIENT_READ_TOKEN: 'new-test-only-authority' };
  const authorityChange = await handle(request(weather2), newAuthority, movedAt, fetcher);
  assert.equal(authorityChange.headers.get('Retry-After'), '45');
  assert.equal((await authorityChange.json()).payload, null);
  assert.equal(forecastCalls, 1);
  assert.equal(unexpectedCalls, 0);
});

test('a concurrent v2 outdoor read retries while weather refreshes a changed GeoLogKit cell', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  sqlite.exec(readFileSync(new URL('../migrations/0002_geologkit_oauth.sql', import.meta.url), 'utf8'));
  const cfg = {
    DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token), PIXOVUE_DAILY_OUTDOOR_ENABLED: 'true',
    PIXOVUE_LOCATION_SOURCE: 'geologkit', GEOLOGKIT_LOCATION_CONSENT: 'true', GEOLOGKIT_DEVICE_ID: 'test-device',
    GEOLOGKIT_CLIENT_ID: 'test-client', GEOLOGKIT_REFRESH_TOKEN: 'r'.repeat(43), GEOLOGKIT_TOKEN_SEAL_KEY: 'A'.repeat(43),
  };
  const expiry = new Date('2026-12-20T10:50:00Z');
  const loserAt = new Date('2026-12-20T10:50:05Z');
  const after = new Date('2026-12-20T10:50:46Z');
  const moved = { ...position, latitude: 36.6789, longitude: 140.7654, observedAt: '2026-12-20T10:49:15Z' };
  const entered = Promise.withResolvers<void>();
  const release = Promise.withResolvers<void>();
  let latest = position;
  const cells: Array<[string | null, string | null]> = [];
  const provider = upstream(extendedSample());
  const fetcher: typeof fetch = async (input, init) => {
    const url = new URL(String(input));
    if (url.href === 'https://api.geologkit.com/oauth/token') {
      return json({
        token_type: 'bearer', access_token: 'a'.repeat(43), refresh_token: 'b'.repeat(43),
        expires_in: 3600, scope: 'geologkit:read geologkit:location',
      });
    }
    if (url.href === 'https://api.geologkit.com/mcp') {
      const { params } = JSON.parse(String(init?.body));
      assert.equal(params.name, 'get_latest_location');
      assert.deepEqual(params.arguments, { device_id: cfg.GEOLOGKIT_DEVICE_ID });
      return json({ result: { structuredContent: { device_id: cfg.GEOLOGKIT_DEVICE_ID, data: {
        status: 'ok', lat: latest.latitude, lon: latest.longitude, observed_at: latest.observedAt,
      } } } });
    }
    if (url.hostname === 'api.open-meteo.com') {
      cells.push([url.searchParams.get('latitude'), url.searchParams.get('longitude')]);
      if (latest === moved) {
        if (cells.length === 2) {
          entered.resolve();
          await release.promise;
        }
        const raw = extendedSample();
        raw.current.time = '2026-12-20T19:45';
        raw.current.temperature_2m = 19;
        return json(raw);
      }
    }
    return provider(input);
  };
  assert.equal((await (await handle(request(weather2), cfg, now, fetcher)).json()).status, 'ok');
  latest = moved;
  const held = await handle(request(weather2), cfg, new Date(moved.observedAt), fetcher);
  assert.equal(held.headers.get('Retry-After'), '45');
  assert.equal((await held.json()).payload, null);

  const winner = handle(request(weather2), cfg, expiry, fetcher);
  let lost: Response;
  try {
    await Promise.race([entered.promise, winner.then(() => assert.fail('weather returned before refreshing'))]);
    lost = await handle(request(outdoor2), cfg, loserAt, fetcher);
  } finally {
    release.resolve();
  }

  const refreshed = await winner;
  assert.equal(lost.status, 200);
  assert.equal(lost.headers.get('Retry-After'), '40');
  const unavailable = await lost.json();
  assert.equal(unavailable.status, 'unavailable');
  assert.equal(unavailable.payload, null);
  assert.equal(refreshed.headers.get('Retry-After'), null);
  assert.equal((await refreshed.json()).status, 'ok');

  const weather = await handle(request(weather2), cfg, after, fetcher);
  const outdoor = await handle(request(outdoor2), cfg, after, fetcher);
  assert.equal(weather.headers.get('Retry-After'), null);
  assert.equal(outdoor.headers.get('Retry-After'), null);
  const currentWeather = await weather.json();
  const currentOutdoor = await outdoor.json();
  assert.equal(currentWeather.status, 'ok');
  assert.equal(currentOutdoor.status, 'ok');
  assert.equal(currentWeather.payload.location.observed_at, moved.observedAt);
  assert.equal(currentOutdoor.payload.location.observed_at, moved.observedAt);
  assert.equal(currentWeather.payload.current.temperature_c, 19);
  assert.equal(currentOutdoor.payload.weather.current.temperatureC, 19);
  assert.deepEqual(cells, [['35.68', '139.77'], ['36.68', '140.77']]);
  assert.deepEqual(sqlite.prepare('SELECT scene FROM scene_cache').all().map(row => row.scene), ['weather:geologkit']);
});

test('a changed weather scope does not advertise an upstream failure backoff', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token), PIXOVUE_DAILY_OUTDOOR_ENABLED: 'true' };
  const initial = await handle(request(weather2), cfg, now, upstream(extendedSample()));
  assert.equal((await initial.json()).status, 'ok');

  const moved = { ...position, latitude: 36.6789, observedAt: '2026-12-20T10:49:15Z' };
  let failedRefreshes = 0;
  const fetcher: typeof fetch = async input => {
    const host = new URL(String(input)).hostname;
    if (host === 'location.example') return json(moved);
    assert.equal(host, 'api.open-meteo.com');
    failedRefreshes++;
    return new Response('', { status: 429, headers: { 'Retry-After': '120' } });
  };
  const failed = await handle(request(weather2), cfg, new Date('2026-12-20T10:50:00Z'), fetcher);
  const backoff = await handle(request(outdoor2), cfg, new Date('2026-12-20T10:50:05Z'), fetcher);
  for (const response of [failed, backoff]) {
    assert.equal(response.status, 200);
    assert.equal(response.headers.get('Retry-After'), null);
    const data = await response.json();
    assert.equal(data.status, 'unavailable');
    assert.equal(data.payload, null);
  }
  assert.equal(failedRefreshes, 1);
});

test('only scoped Weather v2 with a configured indoor source supplies an opaque site ID', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token) };
  let at = now;
  let fix = position;
  const fetcher: typeof fetch = async input => {
    const host = new URL(String(input)).hostname;
    if (host === 'location.example' || host === 'replacement.example') return json(fix);
    const modelAt = Math.floor(at.getTime()/900_000)*900_000;
    const raw = extendedSample();
    raw.current.time = new Date(modelAt + 9 * hour).toISOString().slice(0, 16);
    return upstream(raw)(input);
  };
  const get = async (config: Env = cfg) => (await handle(request(weather2), config, at, fetcher)).json();
  const advance = () => {
    at = new Date(at.getTime() + 31*60_000);
    fix = { ...fix, observedAt: at.toISOString() };
  };

  const first = await get();
  const firstId = first.payload.location.site_id;
  assert.match(firstId, /^[a-f0-9]{16}$/);
  const stored = sqlite.prepare('SELECT json FROM scene_cache WHERE scene=?').get('weather')!;
  const scope = JSON.parse(stored.json as string).payload.scope;
  assert.equal(firstId, (await hashToken(JSON.stringify(['home-site-v1', scope, env.VISTINK_AMBIENT_READ_TOKEN, env.VISTINK_LOCATION_ORIGIN]))).slice(0, 16));
  assert.doesNotMatch(JSON.stringify(first), new RegExp(`${scope}|test-only|location\\.example`));

  advance();
  fix = { ...fix, latitude: fix.latitude + 0.0001 };
  assert.equal((await get()).payload.location.site_id, firstId);
  const legacy = await (await handle(request(weather1), cfg, at, fetcher)).json();
  assert.equal('site_id' in legacy.payload.location, false);

  advance();
  fix = { ...fix, latitude: fix.latitude + 0.02 };
  const movedId = (await get()).payload.location.site_id;
  assert.notEqual(movedId, firstId);

  advance();
  const changedReader = { ...cfg, VISTINK_AMBIENT_READ_TOKEN: 'replacement-token' };
  const readerId = (await get(changedReader)).payload.location.site_id;
  assert.notEqual(readerId, movedId);

  advance();
  const changedOrigin = { ...changedReader, VISTINK_LOCATION_ORIGIN: 'https://replacement.example' };
  const originId = (await get(changedOrigin)).payload.location.site_id;
  assert.notEqual(originId, readerId);

  advance();
  const locationOnly = { ...cfg, VISTINK_AMBIENT_READ_TOKEN: undefined, VISTINK_LOCATION_READ_TOKEN: 'location-only' };
  const locationResponse = await get(locationOnly);
  assert.ok(locationResponse.payload.location);
  assert.equal('site_id' in locationResponse.payload.location, false);

  const fixtureResponse = await (await handle(request(weather2), { ...cfg, MODE: 'fixture' }, now, fetcher)).json();
  assert.equal('site_id' in fixtureResponse.payload.location, false);
});

test('v2 projects a short authorized D1 row through midnight and suppresses an unscoped legacy row', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token) };
  const before = new Date('2026-12-20T14:50:00Z');
  const midnight = new Date('2026-12-20T15:00:00Z');
  const raw = sample();
  raw.current.time = '2026-12-20T23:45';
  await handle(request(weather2), cfg, before, upstream(raw));
  const row = sqlite.prepare('SELECT json FROM scene_cache WHERE scene=?').get('weather')!;
  const saved = JSON.parse(row.json as string);
  assert.ok(saved.payload.scope);
  delete saved.payload.home;
  sqlite.prepare('UPDATE scene_cache SET json=? WHERE scene=?').run(JSON.stringify(saved), 'weather');
  const cachedOnly: typeof fetch = async input => {
    assert.equal(new URL(String(input)).hostname, 'location.example');
    return json(position);
  };
  const response = await handle(request(weather2), cfg, midnight, cachedOnly);
  const migrated = await response.json();
  assert.equal(migrated.status, 'partial');
  assert.equal(migrated.payload.hourly.length, 2);
  assert.equal(migrated.payload.hourly[0].time, '2026-12-21T01:00');
  assert.equal(migrated.payload.hourly[0].is_day, null);
  assert.deepEqual(migrated.payload.daily.map((item: { date: string }) => item.date), ['2026-12-21', '2026-12-22', '2026-12-23', '2026-12-24']);
  delete saved.payload.scope;
  sqlite.prepare('UPDATE scene_cache SET json=? WHERE scene=?').run(JSON.stringify(saved), 'weather');
  const unscoped = await handle(request(weather2), cfg, midnight, cachedOnly);
  assert.equal(unscoped.headers.get('Retry-After'), null);
  const unavailable = await unscoped.json();
  assert.equal(unavailable.status, 'unavailable');
  assert.equal(unavailable.payload, null);
});

test('WBGT compares the announced 2026 range in JST and leaves future seasons unconfirmed', async () => {
  const data = await fetchWeather(env, now, upstream(sample()));
  assert.ok(data);
  const cases = [
    ['2026-04-21T14:59:59Z', 'out_of_season', 'season_closed'],
    ['2026-04-21T15:00:00Z', 'unavailable', 'provider_not_configured'],
    ['2026-10-21T14:59:59Z', 'unavailable', 'provider_not_configured'],
    ['2026-10-21T15:00:00Z', 'out_of_season', 'season_closed'],
    ['2027-07-01T03:00:00Z', 'unknown', 'season_unconfirmed'],
  ] as const;
  for (const [utc, status, reason] of cases) {
    const at = new Date(utc);
    const result: Envelope<DailyOutdoorPayload | OutdoorV2Payload> | null = dailyOutdoorFromWeather({ ...data, fetchedAt: utc, observedAt: utc }, at, true);
    assert.equal(result?.payload?.wbgt.meta.status, status);
    assert.equal(result?.payload?.wbgt.meta.reasonCode, reason);
    assert.equal(result?.payload?.wbgt.meta.periodStart, utc.startsWith('2026') ? '2026-04-22' : undefined);
    assert.equal(result?.payload?.wbgt.meta.periodEnd, utc.startsWith('2026') ? '2026-10-21' : undefined);
    assert.equal(result?.payload?.wbgt.observed.value, null);
    assert.equal(result?.payload?.alert.status, 'unavailable');
  }
});

test('Air Quality and Indoor never return a former authority’s snapshot after credentials change', async t => {
  const { db, sqlite } = database();
  t.after(() => sqlite.close());
  const cfg = { ...env, DB: db, PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token), PIXOVUE_AIR_QUALITY_ENABLED: 'true', AIR_QUALITY_NONCOMMERCIAL_CONFIRMED: 'true' };
  const air = '/v1/pixovue/scenes/air_quality';
  const indoor = '/v1/pixovue/scenes/indoor';
  let airForecasts = 0;
  const fetcher: typeof fetch = async (input, init) => {
    const url = new URL(String(input));
    if (url.pathname === '/v1/location') return json(position);
    if (url.pathname === '/v1/ambient') {
      const temp = new Headers(init?.headers).get('Authorization') === 'Bearer test-only' ? 20 : 30;
      return json({ observedAt: position.observedAt, temperatureC: temp, humidityPct: 50 });
    }
    if (url.hostname === 'air-quality-api.open-meteo.com') {
      airForecasts++;
      const pollutants = ['pm2_5', 'pm10', 'ozone', 'nitrogen_dioxide', 'sulphur_dioxide', 'carbon_monoxide'];
      return json({ hourly_units: { time: 'iso8601', us_aqi: 'USAQI', ...Object.fromEntries(pollutants.map(key=>[key,'μg/m³'])) },
        hourly: { time: ['2026-12-20T10:00', '2026-12-20T11:00'], us_aqi: [42, 43], ...Object.fromEntries(pollutants.map(key=>[key,[7,8]])) } });
    }
    return json({});
  };
  const before = await (await handle(request(air), cfg, now, fetcher)).json();
  assert.equal(before.payload.aqi_us, 42);
  const first = await (await handle(request(indoor), cfg, now, fetcher)).json();
  assert.equal(first.payload.temperatureC, 20);
  const replaced = { ...cfg, VISTINK_AMBIENT_READ_TOKEN: 'synthetic-replacement' };
  const after = await (await handle(request(air), replaced, now, fetcher)).json();
  assert.equal(after.status, 'unavailable');
  assert.equal(after.payload, null);
  assert.equal(airForecasts, 1);
  const second = await (await handle(request(indoor), replaced, now, fetcher)).json();
  assert.equal(second.payload.temperatureC, 30);
  const disabled = await (await handle(request(indoor), { ...cfg, VISTINK_AMBIENT_READ_TOKEN: undefined }, now, fetcher)).json();
  assert.equal(disabled.status, 'unavailable');
});

test('new paths distinguish unsupported endpoint from disabled, bad query and unauthorized responses', async () => {
  const cfg = { MODE: 'fixture', PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(token) };
  const never: typeof fetch = () => { throw Error('unexpected provider call'); };
  for (const path of [weather2, outdoor2, '/v2/pixovue/traffic/nearby']) {
    assert.equal((await handle(request(path, false), cfg, now, never)).status, 401);
    assert.equal((await handle(request(path + '?unexpected=1'), cfg, now, never)).status, 400);
  }
  assert.equal((await handle(request(weather1 + '?unexpected=1'), cfg, now, never)).status, 404);
  const missing = await handle(request('/v2/pixovue/scenes/unsupported'), cfg, now, never);
  assert.equal(missing.status, 404);
  assert.deepEqual(await missing.json(), { error: 'not_found' });
  const revoked = await handle(request(weather2), { ...cfg, MODE: 'live' }, now, never);
  assert.equal(revoked.status, 200);
  assert.equal((await revoked.json()).status, 'unavailable');
});
