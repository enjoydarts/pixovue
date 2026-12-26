import assert from 'node:assert/strict';
import test from 'node:test';
import { handle, hashToken, type Env } from '../src/index.ts';
import type { AirQualityPayload } from '../src/providers/air-quality.ts';
import type { OutdoorV2Payload } from '../src/providers/daily-outdoor.ts';
import type { WeatherPayloadV2 } from '../src/providers/weather.ts';
import type { Envelope } from '../src/types.ts';

const now = new Date('2026-12-20T10:15:00Z');
const deviceToken = 'A'.repeat(43);
async function authenticatedEnv(extra: Partial<Env> = {}): Promise<Env> {
  return { MODE: 'fixture', PIXOVUE_DEVICE_TOKEN_HASHES: await hashToken(deviceToken), ...extra };
}
function req(path: string, token?: string, method = 'GET') {
  return new Request(`https://pixovue.test${path}`, {
    method,
    ...(token ? { headers: { Authorization: `Bearer ${token}` } } : {}),
  });
}

test('serves fixture scenes only to an allowlisted bearer and does not need upstream credentials', async () => {
  const env = await authenticatedEnv();
  for (const scene of ['indoor', 'news', 'journey', 'astronomy', 'cost', 'weather','earth','air_quality','space_weather']) {
    let called = false;
    const response = await handle(req(`/v1/pixovue/scenes/${scene}`, deviceToken), env, now, (async () => {
      called = true;
      return new Response('unexpected');
    }) as typeof fetch);
    assert.equal(response.status, 200);
    const body = await response.json() as { status: string; payload: { date?: string } | null };
    assert.equal(body.status, 'ok');
    assert.ok(body.payload);
    if (scene === 'journey') assert.equal(body.payload.date, '2026-12-20');
    if(scene==='earth')assert.equal((body.payload as {total:number}).total,7);
    if(scene==='air_quality')assert.equal((body as unknown as {observedAt:string|null}).observedAt,null);
    if(scene==='space_weather'){
      const proton=(body.payload as {proton?:{observedAt:number;pfu:number;history:Array<{at:number;pfu:number}>}}).proton;
      assert.ok(proton);
      assert.equal(proton.history.length,48);
      assert.equal(proton.history.at(-1)?.at,proton.observedAt);
      assert.equal(proton.pfu,3.4);
    }
    assert.equal(called, false);
    if(['earth','air_quality','space_weather'].includes(scene)){
      const conditional=req(`/v1/pixovue/scenes/${scene}`,deviceToken);
      conditional.headers.set('If-None-Match',response.headers.get('ETag')!);
      assert.equal((await handle(conditional,env,now)).status,304);
    }
  }
});

test('home fixture routes align their model times when requested between UTC hours', async () => {
  const env = await authenticatedEnv();
  const at = new Date('2026-12-31T14:41:00Z');
  const neverFetch: typeof fetch = async () => { throw new Error('fixtures must use synthetic data'); };

  const air = await handle(req('/v1/pixovue/scenes/air_quality', deviceToken), env, at, neverFetch);
  const aq = await air.json() as Envelope<AirQualityPayload>;
  assert.ok(aq.payload);
  assert.equal(aq.fetchedAt, '2026-12-31T14:41:00Z');
  assert.equal(aq.payload.valid_at, '2026-12-31T14:00:00Z');
  assert.equal(aq.payload.hourly.length, 72);
  assert.deepEqual(aq.payload.hourly[0], { time: aq.payload.valid_at, aqi_us: aq.payload.aqi_us, ...aq.payload.pollutants });
  assert.ok(aq.payload.hourly.every((row,i) => Date.parse(row.time) === Date.parse(aq.payload!.valid_at!) + i * 3600_000));
  assert.ok(aq.payload.hourly.every(row => Number.isFinite(row.ozone) && Number.isFinite(row.nitrogen_dioxide) &&
    Number.isFinite(row.sulphur_dioxide) && Number.isFinite(row.carbon_monoxide)));

  const weather = await handle(req('/v2/pixovue/scenes/weather', deviceToken), env, at, neverFetch);
  const forecast = await weather.json() as Envelope<WeatherPayloadV2>;
  assert.equal(forecast.observedAt, '2026-12-31T14:30:00Z');
  assert.equal(forecast.fetchedAt, aq.fetchedAt);
  assert.equal(forecast.payload?.hourly[0]?.time, '2027-01-01T00:00');
  assert.equal(forecast.payload?.hourly[0]?.is_day, false);
  assert.equal(forecast.payload?.daily[0]?.date, '2026-12-31');

  const outdoor = await handle(req('/v2/pixovue/scenes/outdoor_conditions', deviceToken), env, at, neverFetch);
  const conditions = await outdoor.json() as Envelope<OutdoorV2Payload>;
  assert.equal(conditions.fetchedAt, aq.fetchedAt);
  assert.equal(conditions.payload?.version, 2);
  assert.equal(conditions.payload?.location.observed_at, aq.fetchedAt);
  assert.equal(conditions.payload?.weather.current?.time, '2026-12-31T14:00:00Z');
  assert.equal(conditions.payload?.weather.hourly[1]?.time, '2026-12-31T15:00:00Z');
  assert.equal(conditions.payload?.weather.dailyUvMax[1]?.date, '2027-01-01');
});

test('new live scene providers require independent opt-in and Air requires commercial-use confirmation',async()=>{
 const env=await authenticatedEnv({MODE:'live'});const noFetch:typeof fetch=async()=>{throw new Error('disabled provider was contacted')};
 for(const scene of ['earth','air_quality','space_weather']){
  const response=await handle(req(`/v1/pixovue/scenes/${scene}`,deviceToken),env,now,noFetch);
  assert.equal(response.status,200);assert.equal((await response.json() as {status:string}).status,'unavailable');
 }
 const unconfirmed=await authenticatedEnv({MODE:'live',PIXOVUE_AIR_QUALITY_ENABLED:'true',PIXOVUE_LOCATION_SOURCE:'geologkit'});
 assert.equal((await (await handle(req('/v1/pixovue/scenes/air_quality',deviceToken),unconfirmed,now,noFetch)).json() as {status:string}).status,'unavailable');
});

test('weather uses the independent route and legacy payload format, without a Miruba token', async () => {
  const env = await authenticatedEnv();
  const neverFetch: typeof fetch = async () => { throw new Error('unexpected upstream'); };
  const response = await handle(req('/v1/weather', deviceToken), env, now, neverFetch);
  assert.equal(response.status, 200);
  const legacy = await response.json() as { version: number; current: unknown; daily: unknown[] };
  assert.equal(legacy.version, 1);
  assert.ok(legacy.current);
  assert.equal(legacy.daily.length, 5);
  const live = await authenticatedEnv({ MODE: 'live', MIRUBA_DEVICE_TOKEN: deviceToken });
  const independent = await handle(req('/v1/pixovue/scenes/weather', deviceToken), live, now, neverFetch);
  assert.deepEqual((await independent.json() as {status: string; source: string}).status, 'unavailable');
  assert.equal((await handle(req('/v1/weather', deviceToken), live, now, neverFetch)).status, 503);
  assert.equal((await handle(req('/v1/pixovue/scenes/weather'), env, now, neverFetch)).status, 401);
});

test('rejects missing, malformed and unallowlisted bearer tokens', async () => {
  const env = await authenticatedEnv();
  assert.equal((await handle(req('/v1/pixovue/scenes/news'), env, now)).status, 401);
  assert.equal((await handle(req('/v1/pixovue/scenes/news', 'short'), env, now)).status, 401);
  const other = 'B'.repeat(43);
  assert.equal((await handle(req('/v1/pixovue/scenes/news', other), env, now)).status, 401);
  assert.deepEqual(await (await handle(req('/healthz'), {}, now)).json(), { status: 'ok' });
});

test('enforces methods, scene paths and query allowlists', async () => {
  const env = await authenticatedEnv();
  const method = await handle(req('/v1/pixovue/scenes/news', deviceToken, 'POST'), env, now);
  assert.equal(method.status, 405);
  assert.equal(method.headers.get('Allow'), 'GET');

  assert.equal((await handle(req('/v1/pixovue/scenes/nope', deviceToken), env, now)).status, 404);
  assert.equal((await handle(req('/v1/pixovue/scenes/news?extra=1', deviceToken), env, now)).status, 404);
  assert.equal((await handle(req('/v1/weather?unexpected=1', deviceToken), env, now)).status, 400);
  assert.equal((await handle(req('/v1/traffic?profile=commute&extra=1', deviceToken), env, now)).status, 400);
  assert.equal((await handle(req('/v1/traffic?profile=UPPERCASE', deviceToken), env, now)).status, 400);
  assert.equal((await handle(req('/v1/not-allowlisted', deviceToken), env, now)).status, 404);
  assert.equal((await handle(req('/v1/pixovue/earth/assets/'+ 'a'.repeat(64)+'.png'),env,now)).status,401);
  assert.equal((await handle(req('/v1/pixovue/earth/assets/'+ 'a'.repeat(64)+'.png',deviceToken),env,now)).status,404);
});

test('DMDATA socket accepts empty POST streams but rejects nonempty bodies', async()=>{
  const env=await authenticatedEnv({DMDATA_DEVICE_TOKEN_HASHES:await hashToken(deviceToken)});
  const headers={Authorization:`Bearer ${deviceToken}`};
  const emptyString=new Request('https://pixovue.test/v1/pixovue/dmdata/socket',{method:'POST',headers,body:''});
  assert.ok(emptyString.body,'regression case must carry an empty stream');
  assert.equal((await handle(emptyString,env,now)).status,503); // Passed body validation; fixture gate follows.
  const explicitZero=new Request('https://pixovue.test/v1/pixovue/dmdata/socket',{method:'POST',headers:{...headers,'Content-Length':'0'},body:''});
  assert.equal((await handle(explicitZero,env,now)).status,503);
  const nonempty=new Request('https://pixovue.test/v1/pixovue/dmdata/socket',{method:'POST',headers,body:'x'});
  assert.equal((await handle(nonempty,env,now)).status,400);
});

test('does not proxy Miruba when fixtures are enabled and rejects a noncanonical upstream origin', async () => {
  const env = await authenticatedEnv({ MIRUBA_DEVICE_TOKEN: deviceToken });
  let called = false;
  const response = await handle(req('/v1/traffic?profile=commute', deviceToken), env, now, (async () => {
    called = true;
    return new Response('{}');
  }) as typeof fetch);
  assert.equal(response.status, 503);
  assert.equal(called, false);

  const productionEnv = await authenticatedEnv({ MODE: 'production', MIRUBA_DEVICE_TOKEN: deviceToken,
    MIRUBA_ORIGIN: 'https://attacker.invalid' });
  const rejected = await handle(req('/v1/board', deviceToken), productionEnv, now, (async () => {
    called = true;
    return new Response('{}');
  }) as typeof fetch);
  assert.equal(rejected.status, 503);
  assert.equal(called, false);
});

test('returns unavailable journey when disabled and cache-unconfigured instead of fetching providers', async () => {
  const env = await authenticatedEnv({ MODE: 'production' });
  const unavailable = await handle(req('/v1/pixovue/scenes/journey', deviceToken), env, now);
  assert.equal(unavailable.status, 200);
  const body = await unavailable.json() as { status: string; payload: unknown };
  assert.equal(body.status, 'unavailable');
  assert.equal(body.payload, null);

  const enabled = await handle(req('/v1/pixovue/scenes/journey', deviceToken),
    await authenticatedEnv({ MODE: 'production', GEOLOGKIT_ENABLED: 'true' }), now);
  assert.equal(enabled.status, 503);
});

test('keeps Sifto cost enabled independently and requires the owner cost token', async () => {
  const missing = await authenticatedEnv({ MODE: 'production' });
  const unavailable = await handle(req('/v1/pixovue/scenes/cost', deviceToken), missing, now);
  assert.equal((await unavailable.json() as { status: string }).status, 'unavailable');
  const enabled = await authenticatedEnv({ MODE: 'production', SIFTO_COST_READ_TOKEN: 'pxv_' + 'x'.repeat(43) });
  assert.equal((await handle(req('/v1/pixovue/scenes/cost', deviceToken), enabled, now)).status, 503);
});

test('does not treat an upstream Miruba credential failure as a Pixovue device rejection', async () => {
  const env = await authenticatedEnv({ MODE: 'live', MIRUBA_DEVICE_TOKEN: deviceToken });
  const response = await handle(req('/v1/board', deviceToken), env, now,
    (async () => new Response('{}', { status: 401 })) as typeof fetch);
  assert.equal(response.status, 503);
});

test('infra fixture routes remain authenticated and never contact providers',async()=>{
 const env=await authenticatedEnv();const neverFetch:typeof fetch=async()=>{throw Error('unexpected provider call')};
 for(const path of ['summary','regions?service=aws','world','events/demo-tokyo']){
  const route='/v1/pixovue/infra/'+path;
  assert.equal((await handle(req(route),env,now,neverFetch)).status,401);
  const response=await handle(req(route,deviceToken),env,now,neverFetch);assert.equal(response.status,200);
  assert.ok((await response.json() as any).payload);
  const conditional=req(route,deviceToken);conditional.headers.set('if-none-match',response.headers.get('etag')!);
  assert.equal((await handle(conditional,env,now,neverFetch)).status,304);
 }
 assert.equal((await handle(req('/admin/infra/data',deviceToken),env,now,neverFetch)).status,404);
 const off=await authenticatedEnv({MODE:'live',INFRA_ENABLED:'false'});
 const response=await handle(req('/v1/pixovue/infra/summary',deviceToken),off,now,neverFetch);
 assert.equal((await response.json() as any).status,'unavailable');
});
