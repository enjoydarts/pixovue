import assert from 'node:assert/strict';
import test from 'node:test';
import { fetchWeather } from '../src/providers/weather.ts';
import { dailyOutdoorFromWeather } from '../src/providers/daily-outdoor.ts';
import { SourceError } from '../src/types.ts';

const now = new Date('2026-12-20T10:20:00Z');
const env = { VISTINK_LOCATION_ORIGIN: 'https://location.example', VISTINK_AMBIENT_READ_TOKEN: 'test-only' };
const position = { latitude: 35.6789, longitude: 139.7654, observedAt: '2026-12-20T10:00:00Z' };
const local = (offset: number) => new Date(now.getTime() + 9 * 3600000 + offset * 3600000).toISOString().slice(0, 13) + ':00';
function sample() {
  const current = { time: '2026-12-20T19:15', temperature_2m: 11.2, relative_humidity_2m: 60,
    apparent_temperature: 9, precipitation: 0, weather_code: 3, pressure_msl: 1013,
    wind_speed_10m: 2.34, wind_direction_10m: 315, wind_gusts_10m: 5.3,uv_index:1.2 };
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
