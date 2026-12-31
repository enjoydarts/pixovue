import type { D1Database, ExecutionContext, ForwardableEmailMessage } from '@cloudflare/workers-types';
import { fetchIndoor, indoorOrigin } from './providers/indoor.ts';
import { fetchNews, newsOrigin } from './providers/news.ts';
import type { SiftoCostEnv } from './providers/sifto-cost.ts';
import type { JourneyEnv } from './providers/journey.ts';
import { authorizedJourneyMap, serviceSceneResponse } from './service-scenes-v2.ts';
import type { MyInfraEnv } from './providers/my-infra.ts';
import { fetchGeoLogKitAccess, type GeoLogKitAuthEnv } from './providers/geologkit-auth.ts';
import { fetchAstronomy } from './providers/astronomy.ts';
import { fetchWeather, projectWeatherV2, WEATHER_CACHE_SECONDS, type WeatherPayload } from './providers/weather.ts';
import { airQualityAt, fetchAirQuality } from './providers/air-quality.ts';
import { fetchEarth } from './providers/earth.ts';
import { fetchSpaceWeather } from './providers/space-weather.ts';
import { dailyLifeFixture,selectDailyLifeFixture } from './providers/daily-life-fixtures.ts';
import { readDailyTransitRegistry } from './providers/daily-transit-registry.ts';
import { fetchMaffVegetableWholesale,isSupportedMaffVegetable } from './providers/daily-cost-source.ts';
import { CPI_SERIES,fetchEstatCpi } from './providers/daily-cpi.ts';
import { dailyOutdoorFromWeather, outdoorV2 } from './providers/daily-outdoor.ts';
import { fetchDailyFuel,projectDailyFuel } from './providers/daily-fuel-csv.ts';
import { refreshSatellite, readSatelliteAsset, type SatelliteEnv } from './providers/satellite.ts';
import { readAuthorizedLocation } from './providers/location.ts';
import { fetchTraffic, fetchTrafficLocation, type TrafficEnv } from './providers/traffic.ts';
import { reserveTraffic, deferTraffic, recordTrafficAuthFailure } from './traffic-budget.ts';
import { resolveDisasterArea,spatialArea, type DisasterEnv } from './providers/disaster-area.ts';
import { fetchJmaAlerts, acceptsJmaUpdate, type JmaAlertPayload } from './providers/jma-alerts.ts';
import { fetchTyphoons } from './providers/typhoons.ts';
import { startDmdataSocket, type DmdataEnv } from './providers/dmdata.ts';
import { readSeismicSnapshot, backfillSeismicHistory } from './providers/seismic.ts';
import {historyQuery,listSeismicHistory,seismicHistoryDetail} from './seismic-history.ts';
import { reserveSocket } from './disaster-auth.ts';
import { readScene } from './cache.ts';
import { readScopedScene, pruneScopedScenes } from './scoped-cache.ts';
import { pruneSiftoCostHistory } from './sifto-cost-history.ts';
import { readJourneyMap } from './map-cache.ts';
import { fixture } from './fixture.ts';
import { requestJson, SourceError, unavailable, makeEnvelope, isoSeconds, type Envelope } from './types.ts';
import { readInfraApi, syncInfra, infraFixture, type InfraEnv } from './infra.ts';
import { handleInfraAdmin, readInfraLogo, syncInfraLogos, type InfraAdminEnv } from './infra-admin.ts';
import {acceptPassiveBatch,prunePassiveEvidence,type EvidenceEnv} from './infra-evidence.ts';
import {acceptGeminiCapture,type RenderedEnv} from './infra-rendered-receiver.ts';
import {syncPikaPods} from './infra-pikapods.ts';
import {ATLAS_SOURCE, atlasEnabled, validatePayload, type AtlasFlags} from './internet-health/contract.ts';
import {atlasFixture} from './internet-health/fixture.ts';
import {readAtlasSnapshot,readStreamAtlasSnapshot} from './internet-health/store.ts';
import {atlasPoll} from './internet-health/scheduler.ts';
import {readWorldDetail,readWorldSummary,worldDetailFixture,worldFixture} from './internet-health/world.ts';
import {WORLD_COUNTRIES} from './internet-health/world-countries.ts';
import {ingestAtlasStream} from './internet-health/stream-ingest.ts';
import { galleryImageResponse, pruneGalleryAssets } from './gallery/assets.ts';
import { masterpieceImageResponse, pruneMasterpieceAssets } from './gallery/masterpieces-registry.ts';
import { runMasterpieceJob, updateMasterpieceScores } from './gallery/masterpieces-jobs.ts';
import { pruneGalleryWorkSources } from './gallery/work-sources.ts';
import { galleryFixture, galleryFixtureImage } from './gallery/fixture.ts';
import { gallerySelection, gallerySource, readGallery, type GalleryEnv } from './gallery/service.ts';
import { emptySpaceWeatherAlertSnapshot, snapshotForResponse, spaceWeatherAlertFixture, SPACE_WEATHER_ALERTS_MAX_BYTES } from './space-weather-alerts.ts';
import { pollSpaceWeatherAlerts, readNictWdcArchiveSnapshot, readSpaceWeatherAlertSnapshot, readSpaceWeatherProton, spaceWeatherAlertsEnabled } from './space-weather-alerts-store.ts';
import { NICT_WDC_COLLECTION_MINUTE, NICT_WDC_INTERVAL_MINUTES, nictPublicSnapshot, nictWdcScheduleAllowed } from './nict-public-sources.ts';
import { collectNictWdcArchive, NICT_WDC_CACHE_KEY } from './nict-wdc-collection.ts';
import { receiveNictDailyMail, type NictMailEnv } from './nict-mail-handler.ts';
import { NICT_DAILY_REPORT_CACHE_KEY, readNictDailyReport } from './nict-mail-store.ts';
import { acceptCrashRecord, pruneCrashRecords, type CrashIngestEnv } from './crash-ingest.ts';

export type Env = Parameters<typeof fetchIndoor>[0] & Parameters<typeof fetchNews>[0] & SatelliteEnv &
  SiftoCostEnv & MyInfraEnv &
  JourneyEnv & Parameters<typeof fetchAstronomy>[0] & Parameters<typeof fetchWeather>[0] & GeoLogKitAuthEnv & TrafficEnv & DisasterEnv & DmdataEnv & {
    DB?: D1Database;
    MODE?: string;
    PIXOVUE_DEVICE_TOKEN_HASHES?: string;
    MIRUBA_DEVICE_TOKEN?: string;
    MIRUBA_ORIGIN?: string;
    GEOLOGKIT_ENABLED?: string;
    PIXOVUE_JMA_ALERTS_ENABLED?: string;
    PIXOVUE_TYPHOONS_ENABLED?: string;
    PIXOVUE_EARTH_ENABLED?: string;
    PIXOVUE_AIR_QUALITY_ENABLED?: string;
    AIR_QUALITY_NONCOMMERCIAL_CONFIRMED?: string;
    PIXOVUE_SPACE_WEATHER_ENABLED?: string;
    PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED?: string;
    PIXOVUE_NICT_WDC_ARCHIVE_ENABLED?: string;
    PIXOVUE_NICT_WDC_PERSONAL_PILOT?: string;
    PIXOVUE_DAILY_MAFF_ENABLED?: string;
    PIXOVUE_DAILY_FUEL_ENABLED?: string;
    PIXOVUE_DAILY_CPI_ENABLED?: string;
    ESTAT_CPI_APP_ID?: string;
    PIXOVUE_DAILY_OUTDOOR_ENABLED?: string;
    PIXOVUE_DAILY_TRANSIT_AUTO_ENABLED?: string;
    PIXOVUE_SATELLITE_ENABLED?: string;
    EARTH_IMAGES?: import('@cloudflare/workers-types').R2Bucket;
    DMDATA_ENABLED?: string;
    DMDATA_DEVICE_TOKEN_HASHES?: string;
    DMDATA_CONTRACT_CONFIRMED?: string;
    ATLAS_SOURCE_MODE?: string;
    ATLAS_STREAM_INGEST_TOKEN_HASH?: string;
  } & InfraEnv & InfraAdminEnv & EvidenceEnv & RenderedEnv & AtlasFlags & GalleryEnv & NictMailEnv & CrashIngestEnv;

const scenes = ['indoor', 'news', 'astronomy', 'weather','earth','air_quality','space_weather'] as const;
type Scene = typeof scenes[number];
const sources = { indoor: 'vistink', news: 'sifto', astronomy: 'astronomy', weather: 'open-meteo',earth:'nasa-eonet',air_quality:'open-meteo-air-quality',space_weather:'noaa-swpc' } as const;
const devicePattern = /^[A-Za-z0-9_-]{43}$/;
const digestPattern = /^[a-f0-9]{64}$/;
const weatherV2Path = '/v2/pixovue/scenes/weather';
const outdoorV2Path = '/v2/pixovue/scenes/outdoor_conditions';
const trafficV2Path = '/v2/pixovue/traffic/nearby';

function json(value: unknown, status = 200, extra: Record<string, string> = {}): Response {
  const body = new TextEncoder().encode(JSON.stringify(value));
  if (body.byteLength > 32_768) return json({ error: 'response_too_large' }, 502);
  return new Response(body, {
    status,
    headers: {
      'Content-Type': 'application/json',
      'Content-Length': String(body.byteLength),
      'Cache-Control': 'private, no-store, no-transform',
      'X-Content-Type-Options': 'nosniff',
      ...extra,
    },
  });
}

export async function hashToken(token: string): Promise<string> {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(token));
  return Array.from(new Uint8Array(digest), value => value.toString(16).padStart(2, '0')).join('');
}

async function infraResponse(request:Request,result:Envelope<unknown>|null):Promise<Response>{
  if(!result)return json({error:'not_found'},404);
  const etag='"'+await hashToken(JSON.stringify(result.payload))+'"';
  const headers={'ETag':etag,'Cache-Control':'private, no-cache, no-transform','Vary':'Authorization'};
  if(request.headers.get('if-none-match')===etag)return new Response(null,{status:304,headers});
  return json(result,200,headers);
}

function constantTimeEqual(a: string, b: string): boolean {
  if (a.length !== b.length) return false;
  let difference = 0;
  for (let i = 0; i < a.length; i++) difference |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return difference === 0;
}

async function permitted(request: Request, env: Env): Promise<boolean> {
  const raw = request.headers.get('Authorization') ?? '';
  if (!raw.startsWith('Bearer ') || !devicePattern.test(raw.slice(7))) return false;
  const hashes = (env.PIXOVUE_DEVICE_TOKEN_HASHES ?? '').split(',')
    .map(hash => hash.trim()).filter(hash => digestPattern.test(hash));
  const actual = await hashToken(raw.slice(7));
  const linuxOwnerHash = env.PIXOVUE_LINUX_OWNER_TOKEN_HASH ?? '';
  let matched = digestPattern.test(linuxOwnerHash) && constantTimeEqual(actual, linuxOwnerHash);
  for (const digest of hashes) matched = constantTimeEqual(actual, digest) || matched;
  return matched;
}

function isProxyPath(path: string): boolean {
  return ['/v1/board', '/v1/favorites/summary'].includes(path) ||
    /^\/v1\/favorites\/[A-Z0-9][A-Z0-9._-]{0,31}\.[A-Z0-9]{2,8}$/.test(path);
}

async function proxyMiruba(url: URL, env: Env, fetcher: typeof fetch): Promise<Response> {
  if (url.search) return json({ error: 'bad_query' }, 400);
  if (env.MODE === 'fixture') return json({ error: 'miruba_proxy_disabled_in_fixture' }, 503);
  if (!devicePattern.test(env.MIRUBA_DEVICE_TOKEN ?? '')) return json({ error: 'upstream_unavailable' }, 503);
  const origin = env.MIRUBA_ORIGIN ?? 'https://api.miruba.app';
  if (origin !== 'https://api.miruba.app') return json({ error: 'upstream_unavailable' }, 503);
  try {
    const data = await requestJson(origin + url.pathname + url.search, {
      headers: {
        Authorization: `Bearer ${env.MIRUBA_DEVICE_TOKEN}`,
        Accept: 'application/json',
        'X-Tab5-Firmware': 'pixovue-2.0',
      },
    }, fetcher, 32_768, 35_000);
    return json(data);
  } catch (error) {
    if (error instanceof SourceError) {
      const headers: Record<string, string> = {};
      if (error.retryAfter) headers['Retry-After'] = String(error.retryAfter);
      // The Pixovue credential has already been accepted. An upstream token
      // failure must not put the device into its terminal-auth-blocked state.
      const status = error.status === 401 || error.status === 403 ? 503 : error.status;
      return json({ error: 'upstream_unavailable' }, status >= 400 && status < 600 ? status : 502, headers);
    }
    return json({ error: 'upstream_unavailable' }, 502);
  }
}

// Live traffic content is relayed directly to the device and never persisted in
// the ordinary scene cache. Only the global dispatch budget is written to D1.
async function trafficResponse(url: URL, env: Env, now: Date, fetcher: typeof fetch): Promise<Response> {
  const profile = url.searchParams.get('profile');
  if (url.search && (url.pathname.startsWith('/v1/pixovue/') || url.pathname === trafficV2Path || [...url.searchParams.keys()].length !== 1 || !profile || !/^[-a-z0-9]{1,32}$/.test(profile)))
    return json({ error: 'bad_query' }, 400);
  if (env.MODE === 'fixture') {
    return json({ error: 'traffic_fixture_only_on_device' }, 503);
  }
  if (profile && profile !== 'nearby') return json({ error: 'profile_not_found' }, 404);
  const interval = Number(env.TRAFFIC_INTERVAL_S ?? '3600');
  const limit = Number(env.TRAFFIC_MONTHLY_LIMIT ?? '750');
  const maxAge = Number(env.TRAFFIC_DISPLAY_MAX_AGE_S ?? '1800');
  if (env.TRAFFIC_LICENSE_CONFIRMED !== 'true' || !env.TOMTOM_API_KEY || !env.TRAFFIC_ATTRIBUTION ||
      !Number.isSafeInteger(interval) || interval < 1800 || interval > 86400 || !Number.isSafeInteger(limit) || limit < 1 || limit > 2500 ||
      !Number.isSafeInteger(maxAge) || maxAge < 1 || maxAge > 1800 || !env.DB) return json({ error: 'traffic_unavailable' }, 503);
  if (url.pathname === '/v1/traffic/profiles') return json({ version: 1, mode: 'live', default_profile_id: 'nearby', profiles: [{id: 'nearby', name: '現在地周辺'}] });
  if (url.pathname === '/v1/traffic') return json({ version: 1, source: 'tomtom', mode: 'live', profile_id: 'nearby', status: 'unavailable',
    fetched_at: null, display_until: null, next_fetch_at: null, attribution: null, routes: [] });
  const nowS = Math.floor(now.getTime()/1000);
  const retry = (next: number) => String(Math.min(86400, Math.max(1, next-nowS)));
  try {
    const area = await fetchTrafficLocation(env, now, fetcher);
    if (!area) return json({ error: 'location_unavailable' }, 503, { 'Retry-After': '300' });
    const reservation = await reserveTraffic(env.DB, nowS, interval, limit);
    if (!reservation.allowed) return json({ error: 'traffic_rate_limited' }, 429, { 'Retry-After': retry(reservation.nextAt) });
    try {
      const data = await fetchTraffic(env, area, now, fetcher);
      if (!data) return json({ error: 'traffic_unavailable' }, 503, { 'Retry-After': retry(reservation.nextAt) });
      data.next_fetch_at = new Date(reservation.nextAt * 1000).toISOString().replace(/\.000Z$/, 'Z');
      if (url.pathname === '/v1/traffic/incidents') {
        const { roads: _roads, roads_truncated: _roadsTruncated, restriction_count: _restrictionCount, ...legacy } = data;
        return json(legacy);
      }
      if (url.pathname === trafficV2Path) return json({ ...data, version: 2, location: { observed_at: area.observedAt } });
      return json(data);
    } catch (error) {
      if (error instanceof SourceError) {
        const next = nowS + Math.max(interval,error.retryAfter);
        if (error.status === 401 || error.status === 403) {
          await recordTrafficAuthFailure(env.DB, nowS);
          console.info({ event: 'traffic_provider_auth_rejected', status: error.status });
          return json({ error: 'traffic_credentials_rejected' }, 503, { 'Retry-After': '86400' });
        }
        if (error.status === 429) {
          await deferTraffic(env.DB, next);
          return json({ error: 'traffic_rate_limited' }, 429, { 'Retry-After': retry(next) });
        }
      }
      return json({ error: 'traffic_unavailable' }, 503, { 'Retry-After': retry(reservation.nextAt) });
    }
  } catch { return json({ error: 'traffic_unavailable' }, 503); }
}

function locationAuthority(env: Env) {
  return env.PIXOVUE_LOCATION_SOURCE === 'geologkit'
    ? ['geologkit', env.GEOLOGKIT_CLIENT_ID, env.GEOLOGKIT_REFRESH_TOKEN, env.GEOLOGKIT_DEVICE_ID, env.GEOLOGKIT_TOKEN_SEAL_KEY]
    : ['vistink', env.VISTINK_LOCATION_ORIGIN ?? 'https://api.vistink.com', env.VISTINK_AMBIENT_READ_TOKEN ?? env.VISTINK_LOCATION_READ_TOKEN];
}

interface WeatherRead {
  data: Envelope<WeatherPayload>;
  retryAfter?: number;
}

async function readWeatherScene(env: Env, now: Date, fetcher: typeof fetch): Promise<WeatherRead> {
  const source = 'open-meteo';
  const missing = (): WeatherRead => ({ data: unavailable(source, now) });
  const geologkit = env.PIXOVUE_LOCATION_SOURCE === 'geologkit';
  if (geologkit && env.GEOLOGKIT_LOCATION_CONSENT !== 'true') return missing();
  let location;
  try { location = await readAuthorizedLocation(env, now, fetcher, 24 * 3600_000); }
  catch { return missing(); }
  if (!location) return missing();

  // A single lease per source preserves the existing forecast budget after movement or migration.
  const key = geologkit ? 'weather:geologkit' : 'weather';
  const scope = await hashToken(JSON.stringify([locationAuthority(env), location.latitude.toFixed(2), location.longitude.toFixed(2)]));
  let waitSeconds = 0;
  const data = await readScene(env.DB!, key, source, now, async () => {
    const result = await fetchWeather(env, now, fetcher, location);
    if (result?.payload) result.payload.scope = scope;
    return result;
  }, undefined, seconds => { waitSeconds = seconds; }) as Envelope<WeatherPayload>;
  if (!data.payload) return { data };
  const savedAt = data.payload.location?.observed_at;
  const age = now.getTime() - Date.parse(savedAt);
  if (!(age >= 0 && age < 24 * 3600_000)) return missing();
  if (data.payload.scope === scope) return { data };
  // Withhold the previous location. Only a known scope change can prompt a short retry.
  const result = missing();
  if (typeof data.payload.scope === 'string' && /^[a-f0-9]{64}$/.test(data.payload.scope) &&
      Number.isSafeInteger(waitSeconds) && waitSeconds > 0 && waitSeconds <= WEATHER_CACHE_SECONDS) {
    result.retryAfter = waitSeconds;
  }
  return result;
}

function withWeatherRetry(response: Response, seconds?: number): Response {
  if (response.status === 200 && seconds) response.headers.set('Retry-After', String(seconds));
  return response;
}

function sceneResponse(data: Envelope<unknown> | null, legacyWeather: boolean): Response {
  if (!legacyWeather) return json(data);
  // The legacy wire format has no fetch timestamp. Do not let stale data renew
  // the old client's freshness timer.
  if (!data?.payload || data.status === 'stale') return json({ error: 'upstream_unavailable' }, 503);
  return json(data.payload);
}

async function cachedSceneResponse(request:Request,data:Envelope<unknown>|null):Promise<Response>{
  if(!data)return json(data);
  const etag='"'+await hashToken(JSON.stringify(data))+'"';
  const headers={'ETag':etag,'Cache-Control':'private, no-cache, no-transform','Vary':'Authorization'};
  if(request.headers.get('if-none-match')===etag)return new Response(null,{status:304,headers});
  return json(data,200,headers);
}

const disasterPaths=new Set(['/v1/pixovue/disaster-area','/v1/pixovue/weather-alerts','/v1/pixovue/typhoons','/v1/pixovue/seismic-snapshot','/v2/pixovue/seismic-snapshot']);
const socketPath='/v1/pixovue/dmdata/socket';
const unavailableReason=(source:string,now:Date,reason:string)=>json({...unavailable(source,now),reason});

async function readDailyTransitAutoRegion(env:Env,now:Date,fetcher:typeof fetch,consumer:'transit'|'fuel'='transit'):Promise<string|null>{
  const enabled=consumer==='fuel'?env.PIXOVUE_DAILY_FUEL_ENABLED==='true':env.PIXOVUE_DAILY_TRANSIT_AUTO_ENABLED==='true';
  if(!enabled||!env.DB)return null;
  try{
    const result=await readScene(env.DB,'daily-transit-region','daily-transit-region',now,async()=>{
      const noRegion=()=>({...unavailable('daily-transit-region',now),expiresAt:isoSeconds(new Date(now.getTime()+900_000))});
      let location;try{location=await readAuthorizedLocation(env,now,fetcher,24*3600_000,true);}catch{return noRegion();}
      if(!location||location.accuracyM===null)return noRegion();
      const resolved=spatialArea(location.latitude,location.longitude,location.accuracyM),code=resolved.code?.slice(0,2);
      if(!code||!/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(code))return noRegion();
      return makeEnvelope('daily-transit-region',location.observedAt,now,900,{code},'ok');
    });
    const payload=result.payload as {code?:unknown}|null;return result.status==='stale'||typeof payload?.code!=='string'?null:payload.code;
  }catch{return null;}
}

async function ownerPermitted(request:Request,env:Env):Promise<boolean>{
  return permitted(request,{...env,PIXOVUE_DEVICE_TOKEN_HASHES:env.DMDATA_DEVICE_TOKEN_HASHES});
}
async function hasRequestBody(request:Request):Promise<boolean>{
  const body=request.body;if(body===null)return false;
  const reader=body.getReader();
  try{
    // A POST with an explicit empty stream is valid. Read only until the first
    // byte so a malformed or oversized body is never buffered by this route.
    for(let i=0;i<8;i++){
      const {done,value}=await reader.read();
      if(done)return false;
      if(value?.byteLength)return true;
    }
    return true;
  }finally{
    try{await reader.cancel();}catch{}
    reader.releaseLock();
  }
}
async function socketResponse(request:Request,env:Env,now:Date,fetcher:typeof fetch):Promise<Response>{
  if(!await permitted(request,env)||!await ownerPermitted(request,env))return json({error:'unauthorized'},401);
  if(await hasRequestBody(request))return json({error:'bad_request'},400);
  if(env.MODE==='fixture'||env.DMDATA_ENABLED!=='true'||env.DMDATA_CONTRACT_CONFIRMED!=='true'||!env.DMDATA_API_KEY||!env.DB)
    return json({error:'dmdata_disabled'},503);
  try{
    const token=request.headers.get('Authorization')!.slice(7);
    if(!await reserveSocket(env.DB,await hashToken(token),Math.floor(now.getTime()/1000)))return json({error:'socket_rate_limited'},429,{'Retry-After':'20'});
    const socket=await startDmdataSocket(env,now,fetcher);
    return socket?json(socket):json({error:'socket_unavailable'},503);
  }catch(error){
    if(error instanceof SourceError){
      if(error.status===402)return json({error:'dmdata_contract_required'},503,{'Retry-After':'3600'});
      if(error.status===409)return json({error:'dmdata_socket_limit'},503,{'Retry-After':'60'});
      if(error.status===429)return json({error:'dmdata_rate_limited'},429,{'Retry-After':String(Math.max(20,error.retryAfter))});
    }
    return json({error:'socket_unavailable'},503,{'Retry-After':'60'});
  }
}

async function disasterResponse(request:Request,url:URL,env:Env,now:Date,fetcher:typeof fetch):Promise<Response>{
  if(url.search)return json({error:'bad_query'},400);
  if(env.MODE==='fixture'){
    const at=isoSeconds(now),area={officeCode:'120000',code:'1220700',name:'開発用合成地域',mode:'fixed',locationObservedAt:null};
    if(url.pathname==='/v1/pixovue/disaster-area')return json(makeEnvelope('jma',at,now,300,{version:1,mode:'fixed',areaRevision:'fixture-area',locationObservedAt:null,validUntil:isoSeconds(new Date(now.getTime()+300000)),weather:{state:'resolved',codes:['1220700']},eew:{state:'unavailable',codes:[]},observed:{state:'unavailable',codes:[]},tsunami:{state:'unavailable',codes:[]},area}));
    if(url.pathname==='/v1/pixovue/weather-alerts')return json(makeEnvelope('jma',at,now,300,{version:1,areaRevision:'fixture-area',area,issuer:'開発用合成データ',coverage:'complete',alerts:[{key:'1220700:fixture',code:'fixture',name:'レベル３大雨警報（合成）',targetCode:'1220700',targetName:area.name,level:3,kind:'warning',issuedAt:at}],totalActive:1,truncated:false}));
    if(url.pathname==='/v1/pixovue/typhoons')return json(makeEnvelope('jma',at,now,900,{version:1,coverage:'complete',storms:[],activeCount:0,checkedAt:at}));
    return unavailableReason('dmdata',now,'fixture_no_live_seismic');
  }
  try{
    if(url.pathname==='/v1/pixovue/seismic-snapshot'||url.pathname==='/v2/pixovue/seismic-snapshot'){
      if(!await ownerPermitted(request,env))return json({error:'unauthorized'},401);
      if(env.DMDATA_ENABLED!=='true'||env.DMDATA_CONTRACT_CONFIRMED!=='true'||!env.DMDATA_API_KEY)return unavailableReason('dmdata',now,'disabled');
      if(!env.DB)return json({error:'cache_not_configured'},503);
      const version=url.pathname.startsWith('/v2/')?2:1;
      const cacheKey=version===2?'seismic-snapshot-v2':'seismic-snapshot';
      return json(await readScene(env.DB,cacheKey,'dmdata',now,()=>readSeismicSnapshot(env,now,fetcher,version)));
    }
    if(url.pathname==='/v1/pixovue/typhoons'){
      if(env.PIXOVUE_TYPHOONS_ENABLED!=='true')return unavailableReason('jma',now,'disabled');
      if(!env.DB)return json({error:'cache_not_configured'},503);
      return json(await readScene(env.DB,'typhoons','jma',now,()=>fetchTyphoons(now,fetcher)));
    }
    if(env.PIXOVUE_JMA_ALERTS_ENABLED!=='true' && (url.pathname!=='/v1/pixovue/disaster-area'||env.DMDATA_ENABLED!=='true'))return unavailableReason('jma',now,'disabled');
    // Resolve on every request before reading any region cache. Never reuse an old area when location is unavailable.
    const resolved=await resolveDisasterArea(env,now,fetcher);
    if(url.pathname==='/v1/pixovue/disaster-area')return json(makeEnvelope('jma',resolved.locationObservedAt??isoSeconds(now),now,300,resolved,resolved.area?'ok':'partial'));
    if(!resolved.area)return unavailableReason('jma',now,resolved.reason??'location_unavailable');
    if(!env.DB)return json({error:'cache_not_configured'},503);
    const area=resolved.area;
    const result=await readScene(env.DB,`jma-alerts:${area.revision}`,'jma',now,
      ()=>fetchJmaAlerts({...area,name:area.officialName??area.name,mode:resolved.mode,locationObservedAt:null,locationBasis:undefined},now,fetcher),
      (next,previous)=>acceptsJmaUpdate(next.payload as JmaAlertPayload,previous.payload as JmaAlertPayload));
    if(result.payload){const payload=result.payload as JmaAlertPayload;return json({...result,payload:{...payload,area:{...payload.area,name:area.name,mode:area.mode,locationObservedAt:area.locationObservedAt,locationBasis:area.locationBasis},alerts:payload.alerts.map(alert=>({...alert,targetName:area.name}))}});}
    return json({...result,reason:'upstream_unavailable'});
  }catch{return unavailableReason(url.pathname.endsWith('/seismic-snapshot')?'dmdata':'jma',now,'upstream_unavailable');}
}

export async function handle(request: Request, env: Env, now = new Date(), fetcher: typeof fetch = fetch,
                             defer?: (task: Promise<unknown>) => void): Promise<Response> {
  const url = new URL(request.url);
  if(url.pathname==='/internal/infra/gemini-rendered'){
    if(request.method!=='POST')return json({error:'method_not_allowed'},405,{Allow:'POST'});
    if(url.search)return json({error:'bad_query'},400);
    if(env.MODE!=='live')return json({error:'rendered status disabled'},503);
    const accepted=await acceptGeminiCapture(request,env,now);return json(accepted.body,accepted.status);
  }
  if(url.pathname==='/internal/infra/evidence'){
    if(request.method!=='POST')return json({error:'method_not_allowed'},405,{Allow:'POST'});
    if(url.search)return json({error:'bad_query'},400);
    if(env.MODE!=='live')return json({error:'evidence disabled'},503);
    const accepted=await acceptPassiveBatch(request,env,now);
    return json(accepted.body,accepted.status);
  }
  if(url.pathname==='/internal/internet-health/stream')return ingestAtlasStream(request,env,now);
  if(url.pathname==='/v1/pixovue/diagnostics/crashes'){
    if(request.method!=='POST')return json({error:'method_not_allowed'},405,{Allow:'POST'});
    if(url.search)return json({error:'bad_query'},400);
    if(!await permitted(request,env))return json({error:'unauthorized'},401);
    const tokenHash=await hashToken(request.headers.get('Authorization')!.slice(7));
    const accepted=await acceptCrashRecord(request,env,tokenHash,now);
    return json(accepted.body,accepted.status,accepted.headers);
  }
  if(url.pathname==='/admin/infra'||url.pathname.startsWith('/admin/infra/'))return handleInfraAdmin(request,url,env,now,fetcher);
  if(url.pathname===socketPath){
    if(request.method!=='POST')return json({error:'method_not_allowed'},405,{Allow:'POST'});
    if(url.search)return json({error:'bad_query'},400);
    return socketResponse(request,env,now,fetcher);
  }
  if (request.method !== 'GET') return json({ error: 'method_not_allowed' }, 405, { Allow: 'GET' });
  if (url.pathname === '/healthz' && !url.search) return json({ status: 'ok' });
  if (!await permitted(request, env)) return json({ error: 'unauthorized' }, 401);
  if(url.pathname==='/v1/pixovue/space-weather/alerts'){
    if(url.search)return json({error:'bad_query'},400);
    let snapshot;
    if(env.MODE==='fixture')snapshot=spaceWeatherAlertFixture(Math.floor(now.getTime()/1000));
    else if(!spaceWeatherAlertsEnabled(env))snapshot=emptySpaceWeatherAlertSnapshot(1,false,'disabled');
    else {
      try{snapshot=await readSpaceWeatherAlertSnapshot(env.DB!)??emptySpaceWeatherAlertSnapshot(1);}
      catch{return json({error:'temporarily_unavailable'},503);}
      snapshot=snapshotForResponse(snapshot,Math.floor(now.getTime()/1000));
    }
    const nict=nictPublicSnapshot(snapshot.synthetic,Math.floor(now.getTime()/1000));
    const encoder=new TextEncoder();
    const withNict=JSON.stringify({...snapshot,nict});
    const body=encoder.encode(withNict).byteLength<=SPACE_WEATHER_ALERTS_MAX_BYTES?withNict:JSON.stringify(snapshot);
    const contentLength=encoder.encode(body).byteLength;
    if(contentLength>SPACE_WEATHER_ALERTS_MAX_BYTES)return json({error:'response_too_large'},502);
    const etag='"'+await hashToken(body)+'"';
    const headers={ETag:etag,'Cache-Control':'private, no-cache, no-transform',Vary:'Authorization'};
    if(request.headers.get('if-none-match')===etag)return new Response(null,{status:304,headers});
    return new Response(body,{status:200,headers:{...headers,'Content-Type':'application/json','Content-Length':String(contentLength),'X-Content-Type-Options':'nosniff'}});
  }
  const galleryAsset=/^\/v1\/pixovue\/gallery\/assets\/([a-f0-9]{64})\.jpg$/.exec(url.pathname);
  if(galleryAsset){
    if(url.search)return json({error:'bad_query'},400);
    try{
      const id=galleryAsset[1]!;
      let image:Response|null=null;
      if(env.MODE==='fixture')image=galleryFixtureImage(id);
      else if(env.PIXOVUE_GALLERY_ENABLED==='true'&&env.DB&&env.GALLERY_IMAGES){
        image=await galleryImageResponse(request,env.DB,env.GALLERY_IMAGES,id,now);
        if(!image&&env.PIXOVUE_GALLERY_MASTERPIECES_ENABLED==='true'&&env.PIXOVUE_GALLERY_WIKIMEDIA_ENABLED==='true')
          image=await masterpieceImageResponse(request,env.DB,env.GALLERY_IMAGES,id,now);
      }
      return image??json({error:'not_found'},404);
    }catch{return json({error:'temporarily_unavailable'},503);}
  }
  if(url.pathname==='/v1/pixovue/scenes/gallery'||url.pathname==='/v2/pixovue/scenes/gallery'){
    const selection=gallerySelection(url.searchParams,url.pathname.startsWith('/v2/'));
    if(!selection)return json({error:'bad_query'},400);
    if(env.MODE==='fixture')return json(galleryFixture(now,selection));
    try{return json(await readGallery(env,selection,now,fetcher,defer));}
    catch{return json(unavailable(gallerySource,now));}
  }
  const earthAsset=/^\/v1\/pixovue\/earth\/assets\/([a-f0-9]{64})\.png$/.exec(url.pathname);
  if(earthAsset){
    if(url.search)return json({error:'bad_query'},400);
    if(env.MODE==='fixture')return json({error:'not_found'},404);
    const asset=await readSatelliteAsset(env,earthAsset[1]!,now);
    return asset??json({error:'not_found'},404);
  }
  if(url.pathname==='/v1/pixovue/internet-health'){
    if(url.search)return json({error:'bad_query'},400);
    if(env.MODE==='fixture')return json(atlasFixture(now));
    if(!atlasEnabled(env)||!env.DB)return json(unavailable(ATLAS_SOURCE,now));
    try{
      const result=env.ATLAS_SOURCE_MODE==='stream'?await readStreamAtlasSnapshot(env.DB,now):await readAtlasSnapshot(env.DB,now);
      if(result.source!==ATLAS_SOURCE||(result.payload!==null&&(!validatePayload(result.payload)||result.payload.synthetic)))
        return json(unavailable(ATLAS_SOURCE,now));
      return json(result);
    }catch{return json(unavailable(ATLAS_SOURCE,now));}
  }
  if(url.pathname==='/v1/pixovue/internet-health/world'){
    const country=url.searchParams.get('country');
    if([...url.searchParams.keys()].some(key=>key!=='country')||url.searchParams.getAll('country').length>1||
      (country!==null&&!/^[A-Z]{2}$/.test(country)))return json({error:'bad_query'},400);
    if(country!==null&&!WORLD_COUNTRIES.includes(country))return json({error:'country_not_found'},404);
    if(env.MODE==='fixture')return json(country?worldDetailFixture(country,now):worldFixture(now));
    if(!atlasEnabled(env)||!env.DB)return json({error:'world_unavailable'},503);
    if(env.ATLAS_SOURCE_MODE!==undefined&&!['rest','stream'].includes(env.ATLAS_SOURCE_MODE))return json({error:'world_unavailable'},503);
    const sourceMode=env.ATLAS_SOURCE_MODE==='stream'?'stream':'rest';
    try{
      if(country!==null){const detail=await readWorldDetail(env.DB,country,Math.floor(now.getTime()/1000),sourceMode);return detail?json(detail):json({error:'world_unavailable'},503);}
      const summary=await readWorldSummary(env.DB,Math.floor(now.getTime()/1000),sourceMode);
      return summary?json(summary):json({error:'world_unavailable'},503);
    }catch{return json({error:'world_unavailable'},503);}
  }
  const outdoorVersion2 = url.pathname === outdoorV2Path;
  const dailyMatch=/^\/v1\/pixovue\/scenes\/(transit|fuel_prices|cost_of_living|outdoor_conditions)$/.exec(url.pathname);
  if(dailyMatch || outdoorVersion2){
    const scene = (outdoorVersion2 ? 'outdoor_conditions' : dailyMatch![1]) as 'transit'|'fuel_prices'|'cost_of_living'|'outdoor_conditions';
    const allowed:Record<typeof scene,Set<string>>={transit:new Set(['region','page','favoriteRouteIds','auto']),fuel_prices:new Set(['prefecture','product','auto']),cost_of_living:new Set(['seriesId']),outdoor_conditions:new Set()};
    if([...url.searchParams.keys()].some(key=>!allowed[scene].has(key))||[...url.searchParams.keys()].some(key=>url.searchParams.getAll(key).length!==1))return json({error:'bad_query'},400);
    const region=url.searchParams.get('region'),page=url.searchParams.get('page'),favorites=url.searchParams.get('favoriteRouteIds');
    const auto=url.searchParams.get('auto');
    const prefecture=url.searchParams.get('prefecture'),product=url.searchParams.get('product'),seriesId=url.searchParams.get('seriesId');
    if(scene==='transit'&&(region!==null&&!/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(region)||page!==null&&!/^\d{1,4}$/.test(page)||favorites!==null&&new TextEncoder().encode(favorites).length>520||auto!==null&&auto!=='0'&&auto!=='1'))return json({error:'bad_query'},400);
    if(scene==='fuel_prices'&&(prefecture!==null&&!/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(prefecture)||product!==null&&!['regular','premium','diesel','kerosene'].includes(product)||auto!==null&&auto!=='0'&&auto!=='1'))return json({error:'bad_query'},400);
    if(scene==='cost_of_living'&&seriesId!==null&&((!seriesId.startsWith('maff:tokyo-central:vegetable:')||!isSupportedMaffVegetable(seriesId.slice('maff:tokyo-central:vegetable:'.length)))&&!CPI_SERIES.some(item=>item.id===seriesId)&&!(env.MODE==='fixture'&&seriesId.startsWith('synthetic-'))||new TextEncoder().encode(seriesId).byteLength>96))return json({error:'bad_query'},400);
    if(env.MODE==='fixture'){
      const fixture=dailyLifeFixture(scene,now);if(!fixture)return json(unavailable(`daily-life:${scene}`,now));
      const selected=selectDailyLifeFixture(fixture,scene,url.searchParams);
      if (outdoorVersion2 && selected?.payload && 'weather' in selected.payload)
        return await cachedSceneResponse(request, outdoorV2({ ...selected, payload: selected.payload }, { label: '開発用の合成データ', observed_at: isoSeconds(now) }));
      return selected?await cachedSceneResponse(request,selected):json({error:'selection_not_found'},404);
    }
    if(scene==='transit'){
      const resolvedRegion=region??(auto==='0'?null:await readDailyTransitAutoRegion(env,now,fetcher));
      const result=readDailyTransitRegistry(now,{region:resolvedRegion,page,favoriteRouteIds:favorites});
      return result?await cachedSceneResponse(request,result):json({error:'selection_not_found'},404);
    }
    if(scene==='fuel_prices'&&env.PIXOVUE_DAILY_FUEL_ENABLED==='true'&&env.DB){
      try{
        const resolvedRegion=prefecture??(url.searchParams.get('auto')==='0'?null:await readDailyTransitAutoRegion(env,now,fetcher,'fuel'));
        const cached=await readScene(env.DB,'daily-fuel','fuel-retail-csv',now,()=>fetchDailyFuel(now,fetcher));
        const projected=projectDailyFuel(cached,resolvedRegion,product,now);
        return projected?await cachedSceneResponse(request,projected):await cachedSceneResponse(request,unavailable('fuel-retail-csv',now));
      }catch{return await cachedSceneResponse(request,unavailable('fuel-retail-csv',now));}
    }
    if(scene==='cost_of_living'&&(env.PIXOVUE_DAILY_MAFF_ENABLED==='true'||env.PIXOVUE_DAILY_CPI_ENABLED==='true')&&env.DB){
      try{
        let maffResult:Envelope<unknown>|null=null,cpiResult:Envelope<unknown>|null=null;
        try{if(env.PIXOVUE_DAILY_MAFF_ENABLED==='true')maffResult=await readScene(env.DB,'daily-cost','maff-tokyo-central-vegetable-wholesale',now,()=>fetchMaffVegetableWholesale(true,now,fetcher));}catch{}
        try{if(env.PIXOVUE_DAILY_CPI_ENABLED==='true')cpiResult=await readScene(env.DB,'daily-cpi','estat-cpi',now,()=>fetchEstatCpi(true,env.ESTAT_CPI_APP_ID,now,fetcher));}catch{}
        const maff=maffResult?.payload as (import('./providers/daily-life-contract.ts').DailyCostPayload&{seriesCatalog?:Array<{definition:import('./providers/daily-life-contract.ts').DailyPricePoint;history:import('./providers/daily-life-contract.ts').DailySeriesHistoryPoint[]}>})|null;
        const cpi=cpiResult?.payload as import('./providers/daily-life-contract.ts').DailyCpiPayload|null;
        if(!maff&&!cpi)return await cachedSceneResponse(request,maffResult??cpiResult??unavailable('daily-cost',now));
        const maffCatalog=(maff?.seriesCatalog??[]).map(item=>maffResult?.status==='stale'?{...item,definition:{...item.definition,meta:{...item.definition.meta,status:'stale' as const}}}:item);
        const cpiCatalog=(cpi?.seriesCatalog??[]).map(item=>cpiResult?.status==='stale'?{...item,definition:{...item.definition,meta:{...item.definition.meta,status:'stale' as const}}}:item);
        const selectedId=seriesId??maffCatalog[0]?.definition.seriesId??cpiCatalog[0]?.definition.seriesId??null;
        let maffSelected=maffCatalog.find(item=>item.definition.seriesId===selectedId)??null;
        let cpiSelected=cpiCatalog.find(item=>item.definition.seriesId===selectedId)??null;
        if(!maffSelected&&!cpiSelected&&seriesId===null){maffSelected=maffCatalog[0]??null;if(!maffSelected)cpiSelected=cpiCatalog[0]??null;}
        const base=maff??{version:1 as const,status:cpi!.status,attribution:cpi!.attribution,revision:cpi!.revision,cards:[],selectedSeries:null,cpi:{series:[],selectedSeriesId:null,history:[]},meta:cpi!.meta};
        const sourceResult=cpiSelected?cpiResult!:maffSelected?maffResult!:maffResult?.payload?maffResult:cpiResult!;
        const activePayload=(sourceResult===cpiResult?cpi:maff)??cpi??maff!;
        const activeMeta={...activePayload.meta,status:sourceResult.status==='stale'?'stale' as const:activePayload.meta.status};
        const cards=maffResult?.status==='stale'?base.cards.map(point=>({...point,meta:{...point.meta,status:'stale' as const}})):base.cards;
        const payload={...base,cards,selectedSeries:maffSelected,cpi:{series:cpiCatalog.map(item=>item.definition),selectedSeriesId:cpiSelected?.definition.seriesId??null,history:cpiSelected?.history??[]},meta:activeMeta,status:activeMeta.status};
        const {seriesCatalog:_internalCatalog,...publicPayload}=payload;
        return await cachedSceneResponse(request,{...sourceResult,payload:publicPayload});
      }catch{return await cachedSceneResponse(request,unavailable('daily-cost',now));}
    }
    if(scene==='outdoor_conditions'&&env.PIXOVUE_DAILY_OUTDOOR_ENABLED==='true'&&env.DB){
      try{
        const { data, retryAfter } = await readWeatherScene(env, now, fetcher);
        const projected = dailyOutdoorFromWeather(data, now, outdoorVersion2);
        const response = await cachedSceneResponse(request, projected ?? unavailable('open-meteo-outdoor', now));
        return outdoorVersion2 ? withWeatherRetry(response, retryAfter) : response;
      }catch{return await cachedSceneResponse(request,unavailable('open-meteo-outdoor',now));}
    }
    const blocked=unavailable(`daily-life:${scene}`,now);
    return json({...blocked,reason:scene==='outdoor_conditions'?'feature_or_consent_disabled':'source_or_feature_disabled'});
  }
  if(url.pathname.startsWith('/v1/pixovue/infra/')){
    if(env.MODE==='fixture'){const result=infraFixture(url.pathname,url,now);return infraResponse(request,result)}
    if(env.INFRA_ENABLED!=='true'||!env.DB)return unavailableReason('infra',now,'disabled');
    if(/^\/v1\/pixovue\/infra\/logos\/[a-f0-9]{64}\.png$/.test(url.pathname))return readInfraLogo(env,url.pathname.split("/").at(-1)!.replace(/\.png$/,""),now);
    try {const result=await readInfraApi(env.DB,url.pathname,url,now,{recovery:env.INFRA_RECOVERY_ENABLED==='true',evidence:env.INFRA_EVIDENCE_ENABLED==='true',rendered:env.INFRA_GEMINI_RENDERED_ENABLED==='true',pikapods:env.INFRA_PIKAPODS_ENABLED==='true'});return infraResponse(request,result);}
    catch{return unavailableReason('infra',now,'upstream_unavailable');}
  }
  if(url.pathname==='/v1/pixovue/seismic-history'||url.pathname.startsWith('/v1/pixovue/seismic-history/')){
    if(!await ownerPermitted(request,env))return json({error:'unauthorized'},401);
    if(env.MODE==='fixture'||env.DMDATA_ENABLED!=='true'||!env.DB)return unavailableReason('dmdata',now,'disabled');
    try {
      const region=await resolveDisasterArea(env,now,fetcher);
      if(url.pathname==='/v1/pixovue/seismic-history'){
        const query=historyQuery(url);if(!query)return json({error:'bad_query'},400);
        return json(await listSeismicHistory(env.DB,query,region,now));
      }
      const id=/^\/v1\/pixovue\/seismic-history\/([0-9A-Za-z_-]{1,40})$/.exec(url.pathname)?.[1];
      if(!id||[...url.searchParams.keys()].some(k=>k!=='cursor'||url.searchParams.getAll(k).length!==1))return json({error:'bad_query'},400);
      const result=await seismicHistoryDetail(env.DB,id,url.searchParams.get('cursor'),region,now);
      return result?json(result):json({error:'not_found'},404);
    }catch{return unavailableReason('dmdata',now,'upstream_unavailable');}
  }
  if(disasterPaths.has(url.pathname))return disasterResponse(request,url,env,now,fetcher);
  if ([trafficV2Path, '/v1/pixovue/traffic/nearby', '/v1/traffic/nearby', '/v1/traffic/profiles', '/v1/traffic', '/v1/traffic/incidents'].includes(url.pathname))
    return trafficResponse(url, env, now, fetcher);
  if (isProxyPath(url.pathname)) return proxyMiruba(url, env, fetcher);
  const serviceScene = await serviceSceneResponse(url, env, now, fetcher);
  if (serviceScene) return json(serviceScene.body, serviceScene.status);
  const mapMatch = /^\/v1\/pixovue\/journey\/map\/([0-9a-f-]{36})$/.exec(url.pathname);
  if (mapMatch && !url.search) {
    if (env.MODE === 'fixture' || env.GEOLOGKIT_ENABLED !== 'true' || env.GEOLOGKIT_MAP_ENABLED !== 'true' ||
        env.GEOLOGKIT_LOCATION_CONSENT !== 'true' || !env.DB) return json({ error: 'not_found' }, 404);
    try {
      if (!await authorizedJourneyMap(mapMatch[1]!, { ...env, DB: env.DB }, now, fetcher)) return json({ error: 'not_found' }, 404);
      const png = await readJourneyMap(env.DB, mapMatch[1]!, now);
      if (!png) return json({ error: 'not_found' }, 404);
      return new Response(png.slice().buffer, { headers: {
        'Content-Type': 'image/png', 'Content-Length': String(png.byteLength),
        'Cache-Control': 'private, no-store, no-transform', 'X-Content-Type-Options': 'nosniff',
      }});
    } catch { return json({ error: 'temporarily_unavailable' }, 503); }
  }

  const legacyWeather = url.pathname === '/v1/weather';
  const weatherVersion2 = url.pathname === weatherV2Path;
  if ((legacyWeather || weatherVersion2) && url.search) return json({ error: 'bad_query' }, 400);
  const match = /^\/v1\/pixovue\/scenes\/(indoor|news|astronomy|weather|earth|air_quality|space_weather)$/.exec(url.pathname);
  if (!match && !legacyWeather && !weatherVersion2) return json({ error: 'not_found' }, 404);
  const newsRoute = match?.[1] === 'news';
  let newsPaged = false;
  let newsContinuation: { id:string; part:number; revision:string } | undefined;
  if (url.search) {
    if (!newsRoute) return json({ error: 'not_found' }, 404);
    const keys = [...url.searchParams.keys()];
    if (keys.some(key => !['paged','id','part','revision'].includes(key))) return json({error:'not_found'},404);
    if (new Set(keys).size !== keys.length || url.searchParams.get('paged') !== '1') return json({ error:'bad_query' },400);
    const id = url.searchParams.get('id'), part = url.searchParams.get('part'), revision = url.searchParams.get('revision');
    if (id !== null || part !== null || revision !== null) {
      if (id === null || part === null || revision === null || !/^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$/.test(id) ||
          !/^(0|[1-9][0-9]*)$/.test(part) || !Number.isSafeInteger(Number(part)) || !/^[0-9a-f]{64}$/.test(revision))
        return json({error:'bad_query'},400);
      newsContinuation = {id,part:Number(part),revision};
    }
    newsPaged = true;
  }
  const scene = legacyWeather || weatherVersion2 ? 'weather' : match![1] as Scene;
  if (!scenes.includes(scene)) return json({ error: 'not_found' }, 404);
  if (env.MODE === 'fixture' && newsContinuation) return json({error:'not_found'},404);
  if (env.MODE === 'fixture') return weatherVersion2 ? json(fixture('weather_v2', now)) : scene==='earth'||scene==='air_quality'||scene==='space_weather'
    ? await cachedSceneResponse(request,fixture(scene,now)) : sceneResponse(fixture(scene, now), legacyWeather);
  if ((scene === 'indoor' && !env.VISTINK_AMBIENT_READ_TOKEN) ||
      (scene === 'news' && !env.SIFTO_NEWS_READ_TOKEN) ||
      ((scene === 'astronomy' || scene === 'weather' || scene==='air_quality') && env.PIXOVUE_LOCATION_SOURCE!=='geologkit' && !env.VISTINK_AMBIENT_READ_TOKEN && !env.VISTINK_LOCATION_READ_TOKEN)) {
    return sceneResponse(unavailable(sources[scene], now), legacyWeather);
  }
  if(scene==='earth'&&env.PIXOVUE_EARTH_ENABLED!=='true'&&env.PIXOVUE_SATELLITE_ENABLED!=='true')return sceneResponse(unavailable(sources[scene],now),legacyWeather);
  if(scene==='air_quality'&&(env.PIXOVUE_AIR_QUALITY_ENABLED!=='true'||env.AIR_QUALITY_NONCOMMERCIAL_CONFIRMED!=='true'))return sceneResponse(unavailable(sources[scene],now),legacyWeather);
  if(scene==='space_weather'&&env.PIXOVUE_SPACE_WEATHER_ENABLED!=='true')return sceneResponse(unavailable(sources[scene],now),legacyWeather);
  if (scene === 'news' && newsContinuation) {
    try {
      const data = await fetchNews(env, now, fetcher, {continuation:newsContinuation});
      return data ? sceneResponse(data, false) : json({error:'temporarily_unavailable'},502);
    } catch (error) {
      return error instanceof SourceError && error.status === 404 ? json({error:'not_found'},404) : json({error:'temporarily_unavailable'},503);
    }
  }
  if (!env.DB) return json({ error: 'cache_not_configured' }, 503);
  if (scene === 'weather') {
    try {
      const { data, retryAfter } = await readWeatherScene(env, now, fetcher);
      if (weatherVersion2) {
        const scope = data.payload?.scope;
        const token = env.VISTINK_AMBIENT_READ_TOKEN;
        const origin = token ? indoorOrigin(env) : null;
        const siteId = scope && origin
          ? (await hashToken(JSON.stringify(['home-site-v1', scope, token, origin.origin]))).slice(0, 16)
          : undefined;
        return withWeatherRetry(sceneResponse(projectWeatherV2(data, now, siteId), false), retryAfter);
      }
      const p = data.payload;
      if (!p) return sceneResponse(data, legacyWeather);
      if (!p.current && !p.hourly.length && !p.daily.length) return sceneResponse(unavailable(sources.weather, now), legacyWeather);
      const { outdoor: _outdoor, home: _home, scope: _scope, ...payload } = p;
      return sceneResponse({ ...data, payload }, legacyWeather);
    } catch {
      return json({ error: 'temporarily_unavailable' }, 503);
    }
  }
  if(scene==='air_quality'){
    try{
      const location=await readAuthorizedLocation(env,now,fetcher,24*3600_000);
      if(!location)return sceneResponse(unavailable(sources[scene],now),legacyWeather);
      const latitude=Math.round(location.latitude*10)/10,longitude=Math.round(location.longitude*10)/10;
      const scope=(await hashToken(JSON.stringify([locationAuthority(env),latitude.toFixed(1),longitude.toFixed(1)]))).slice(0,32);
      const data=await readScopedScene(env.DB,'air_quality',scope,sources[scene],now,
        ()=>fetchAirQuality(env,now,fetcher,{...location,latitude,longitude}),
        {maxStaleSeconds:24*3600,minimumNewScopeIntervalSeconds:15*60,scopeFamily:'open-meteo-air-quality'});
      const air=data as Envelope<import('./providers/air-quality.ts').AirQualityPayload>;
      if(air.payload&&now.getTime()-Date.parse(air.payload.location.observed_at)>=24*3600_000)
        return await cachedSceneResponse(request,unavailable(sources[scene],now));
      return await cachedSceneResponse(request,airQualityAt(air,now));
    }catch{return sceneResponse(unavailable(sources[scene],now),legacyWeather);}
  }
  const loader = async (previous?:Envelope<unknown>) => {
    switch (scene) {
      case 'indoor': return fetchIndoor(env, now, fetcher);
      case 'news': return fetchNews(env, now, fetcher, {legacy:!newsPaged});
      case 'astronomy': return fetchAstronomy(env, now, fetcher);
      case 'earth': return fetchEarth(env,now,fetcher,previous);
      case 'space_weather': return fetchSpaceWeather(env.DB!,now,fetcher);
    }
  };
  try {
    const cacheKey = scene === 'indoor'
      ? `${scene}:${await hashToken(JSON.stringify([env.VISTINK_LOCATION_ORIGIN ?? 'https://api.vistink.com', env.VISTINK_AMBIENT_READ_TOKEN]))}`
      : scene === 'news' ? `news:${newsPaged ? "paged-v1" : "legacy-v2"}:${await hashToken(JSON.stringify([newsOrigin(env), env.SIFTO_NEWS_READ_TOKEN?.trim()]))}`
      : scene === 'astronomy' && env.PIXOVUE_LOCATION_SOURCE === 'geologkit' ? `${scene}:geologkit` : scene;
    let data = await readScene(env.DB, cacheKey, sources[scene], now, loader);
    if(scene==='space_weather'){
      const epoch=Math.floor(now.getTime()/1000);
      const [proton,nict,nictReport]=await Promise.all([readSpaceWeatherProton(env.DB,epoch),readNictWdcArchiveSnapshot(env.DB,epoch),
        env.PIXOVUE_NICT_MAIL_ENABLED==='true'?readNictDailyReport(env.DB,epoch).catch(()=>null):null]);
      if((proton||nict)&&data?.payload&&typeof data.payload==='object'&&!Array.isArray(data.payload))
        data={...data,payload:{...(data.payload as Record<string,unknown>),...(proton?{proton}:{}),...(nict?{nict}:{})}};
      const response=nictReport?{...data,nictReport}:data;
      return await cachedSceneResponse(request,response);
    }
    if(scene==='earth')return await cachedSceneResponse(request,data);
    return sceneResponse(data, legacyWeather);
  } catch {
    return json({ error: 'temporarily_unavailable' }, 503);
  }
}

export default {
  fetch(request: Request, env: Env, _ctx: ExecutionContext) {
    return handle(request, env, new Date(), fetch, task=>_ctx.waitUntil(task));
  },
  email(message: ForwardableEmailMessage, env:Env) {
    return receiveNictDailyMail(message,env,Math.floor(Date.now()/1000));
  },
  async scheduled(controller: {scheduledTime:number}, env:Env, _ctx:ExecutionContext) {
    const started=Date.now();
    const now=new Date(controller.scheduledTime);
    if(env.MODE!=='live'||!env.DB)return;
    const tickMinute=Math.floor(controller.scheduledTime/60_000);
    const dailyTick=tickMinute%1440===0;
    // At shared 15-minute ticks, complete the existing disaster acquisition
    // before dispatching the optional infrastructure workloads.
    if(env.DMDATA_ENABLED==='true'&&env.DMDATA_CONTRACT_CONFIRMED==='true'&&tickMinute%15===0){
      await Promise.allSettled([readScene(env.DB,'seismic-snapshot','dmdata',now,async()=>{const start=performance.now();const snapshot=await readSeismicSnapshot(env,now);if(performance.now()-start<8000)await backfillSeismicHistory(env,now);return snapshot;})]);
    }
    const fiveMinuteTick=tickMinute%5===0;
    if(fiveMinuteTick&&env.INFRA_ENABLED==='true')await Promise.allSettled([syncInfra(env,now),syncInfraLogos(env,now),syncPikaPods(env,now),...(env.INFRA_EVIDENCE_ENABLED==='true'&&dailyTick?[prunePassiveEvidence(env.DB,now)]:[])]);
    if(dailyTick&&env.PIXOVUE_CRASH_INGEST_ENABLED==='true')await Promise.allSettled([pruneCrashRecords(env.DB)]);
    if(fiveMinuteTick&&atlasEnabled(env)&&env.ATLAS_SOURCE_MODE!=='stream'&&Date.now()-started<35_000)
      await Promise.allSettled([atlasPoll(env,now,fetch,started+55_000)]);
    const ambientJobs:Promise<unknown>[]=[];
    if(fiveMinuteTick&&(env.PIXOVUE_EARTH_ENABLED==='true'||env.PIXOVUE_SATELLITE_ENABLED==='true'))ambientJobs.push(readScene(env.DB,'earth','nasa-eonet',now,(previous)=>fetchEarth(env,now,fetch,previous)));
    if(fiveMinuteTick&&env.PIXOVUE_SPACE_WEATHER_ENABLED==='true')ambientJobs.push(readScene(env.DB,'space_weather','noaa-swpc',now,()=>fetchSpaceWeather(env.DB!,now)));
    if(spaceWeatherAlertsEnabled(env))ambientJobs.push(pollSpaceWeatherAlerts(env.DB!,now,fetch));
    if(tickMinute%NICT_WDC_INTERVAL_MINUTES===NICT_WDC_COLLECTION_MINUTE&&
      nictWdcScheduleAllowed(env.PIXOVUE_NICT_WDC_ARCHIVE_ENABLED==='true',env.PIXOVUE_NICT_WDC_PERSONAL_PILOT==='true'))
      ambientJobs.push(collectNictWdcArchive(env.DB,Math.floor(now.getTime()/1000),fetch,true)
        .then(result=>console.log('nict_wdc_archive_poll',result)));
    if(dailyTick){
      ambientJobs.push(pruneSiftoCostHistory(env.DB,now));
      ambientJobs.push(env.DB.prepare('DELETE FROM scene_cache WHERE scene IN (?1,?2) AND expires_at<=?3')
        .bind(NICT_WDC_CACHE_KEY,NICT_DAILY_REPORT_CACHE_KEY,Math.floor(now.getTime()/1000)).run());
      if(env.PIXOVUE_AIR_QUALITY_ENABLED==='true'||env.PIXOVUE_GALLERY_ENABLED==='true'||env.GEOLOGKIT_ENABLED==='true'||
        env.SIFTO_COST_READ_TOKEN||env.PIXOVUE_MY_INFRA_ENABLED==='true')ambientJobs.push(pruneScopedScenes(env.DB,now));
      if(env.PIXOVUE_GALLERY_ENABLED==='true'&&env.GALLERY_IMAGES){
        ambientJobs.push(pruneGalleryAssets(env.DB,env.GALLERY_IMAGES,now));
        ambientJobs.push(pruneGalleryWorkSources(env.DB,now));
        if(env.PIXOVUE_GALLERY_WIKIMEDIA_ENABLED==='true')
          ambientJobs.push(pruneMasterpieceAssets(env.DB,env.GALLERY_IMAGES,now));
        ambientJobs.push(env.DB.prepare('DELETE FROM gallery_refresh_budget WHERE day<?1')
          .bind(new Date(now.getTime()-40*86400_000).toISOString().slice(0,10)).run());
      }
    }
    if(ambientJobs.length)await Promise.allSettled(ambientJobs);
    if(fiveMinuteTick&&Date.now()-started<35_000&&env.PIXOVUE_GALLERY_ENABLED==='true'&&
      env.PIXOVUE_GALLERY_WIKIMEDIA_ENABLED==='true'&&env.GALLERY_IMAGES){
      if(tickMinute%1440===15)
        await updateMasterpieceScores(env.DB,now).catch(()=>console.warn('gallery_masterpieces_score_failed'));
      await runMasterpieceJob(env.DB,env.GALLERY_IMAGES,now,fetch,env.PIXOVUE_GALLERY_SOFTWARE_JPEG==='true').catch(()=>{
        console.warn(JSON.stringify({event:'gallery_masterpieces_job',result:'failed'}));
      });
    }
  },
};
