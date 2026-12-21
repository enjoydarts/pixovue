import type { D1Database, ExecutionContext } from '@cloudflare/workers-types';
import { fetchIndoor } from './providers/indoor.ts';
import { fetchNews } from './providers/news.ts';
import { fetchSiftoCost } from './providers/sifto-cost.ts';
import { fetchJourney } from './providers/journey.ts';
import { fetchGeoLogKitAccess, type GeoLogKitAuthEnv } from './providers/geologkit-auth.ts';
import { fetchAstronomy } from './providers/astronomy.ts';
import { fetchWeather } from './providers/weather.ts';
import { fetchTraffic, fetchTrafficLocation, type TrafficEnv } from './providers/traffic.ts';
import { reserveTraffic, deferTraffic, recordTrafficAuthFailure } from './traffic-budget.ts';
import { readScene } from './cache.ts';
import { readJourneyMap } from './map-cache.ts';
import { fixture } from './fixture.ts';
import { requestJson, SourceError, unavailable, type Envelope } from './types.ts';

export type Env = Parameters<typeof fetchIndoor>[0] & Parameters<typeof fetchNews>[0] &
  Parameters<typeof fetchSiftoCost>[0] &
  Parameters<typeof fetchJourney>[0] & Parameters<typeof fetchAstronomy>[0] & Parameters<typeof fetchWeather>[0] & GeoLogKitAuthEnv & TrafficEnv & {
    DB?: D1Database;
    MODE?: string;
    PIXOVUE_DEVICE_TOKEN_HASHES?: string;
    MIRUBA_DEVICE_TOKEN?: string;
    MIRUBA_ORIGIN?: string;
    GEOLOGKIT_ENABLED?: string;
  };

const scenes = ['indoor', 'news', 'journey', 'astronomy', 'cost', 'weather'] as const;
type Scene = typeof scenes[number];
const sources = { indoor: 'vistink', news: 'sifto', journey: 'geologkit', astronomy: 'astronomy', cost: 'sifto', weather: 'open-meteo' } as const;
const devicePattern = /^[A-Za-z0-9_-]{43}$/;
const digestPattern = /^[a-f0-9]{64}$/;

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
  let matched = false;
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
  if (url.search && (url.pathname.startsWith('/v1/pixovue/') || [...url.searchParams.keys()].length !== 1 || !profile || !/^[-a-z0-9]{1,32}$/.test(profile)))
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

function sceneResponse(data: Envelope<unknown> | null, legacyWeather: boolean): Response {
  if (!legacyWeather) return json(data);
  // The legacy wire format has no fetch timestamp. Do not let stale data renew
  // the old client's freshness timer.
  if (!data?.payload || data.status === 'stale') return json({ error: 'upstream_unavailable' }, 503);
  return json(data.payload);
}

export async function handle(request: Request, env: Env, now = new Date(), fetcher: typeof fetch = fetch): Promise<Response> {
  const url = new URL(request.url);
  if (request.method !== 'GET') return json({ error: 'method_not_allowed' }, 405, { Allow: 'GET' });
  if (url.pathname === '/healthz' && !url.search) return json({ status: 'ok' });
  if (!await permitted(request, env)) return json({ error: 'unauthorized' }, 401);
  if (['/v1/pixovue/traffic/nearby', '/v1/traffic/nearby', '/v1/traffic/profiles', '/v1/traffic', '/v1/traffic/incidents'].includes(url.pathname))
    return trafficResponse(url, env, now, fetcher);
  if (isProxyPath(url.pathname)) return proxyMiruba(url, env, fetcher);
  const mapMatch = /^\/v1\/pixovue\/journey\/map\/([0-9a-f-]{36})$/.exec(url.pathname);
  if (mapMatch && !url.search) {
    if (env.MODE === 'fixture' || env.GEOLOGKIT_ENABLED !== 'true' || env.GEOLOGKIT_MAP_ENABLED !== 'true' ||
        env.GEOLOGKIT_LOCATION_CONSENT !== 'true' || !env.DB) return json({ error: 'not_found' }, 404);
    try {
      const png = await readJourneyMap(env.DB, mapMatch[1]!, now);
      if (!png) return json({ error: 'not_found' }, 404);
      return new Response(png.slice().buffer, { headers: {
        'Content-Type': 'image/png', 'Content-Length': String(png.byteLength),
        'Cache-Control': 'private, no-store, no-transform', 'X-Content-Type-Options': 'nosniff',
      }});
    } catch { return json({ error: 'temporarily_unavailable' }, 503); }
  }

  const legacyWeather = url.pathname === '/v1/weather';
  if (legacyWeather && url.search) return json({ error: 'bad_query' }, 400);
  const match = /^\/v1\/pixovue\/scenes\/(indoor|news|journey|astronomy|cost|weather)$/.exec(url.pathname);
  if ((!match && !legacyWeather) || url.search) return json({ error: 'not_found' }, 404);
  const scene = legacyWeather ? 'weather' : match![1] as Scene;
  if (!scenes.includes(scene)) return json({ error: 'not_found' }, 404);
  if (env.MODE === 'fixture') return sceneResponse(fixture(scene, now), legacyWeather);
  if ((scene === 'journey' && env.GEOLOGKIT_ENABLED !== 'true') ||
      (scene === 'news' && !env.SIFTO_NEWS_READ_TOKEN) ||
      (scene === 'cost' && !env.SIFTO_COST_READ_TOKEN) ||
      ((scene === 'astronomy' || scene === 'weather') && !env.VISTINK_AMBIENT_READ_TOKEN && !env.VISTINK_LOCATION_READ_TOKEN)) {
    return sceneResponse(unavailable(sources[scene], now), legacyWeather);
  }
  if (!env.DB) return json({ error: 'cache_not_configured' }, 503);
  const loader = async () => {
    switch (scene) {
      case 'indoor': return fetchIndoor(env, now, fetcher);
      case 'news': return fetchNews(env, now, fetcher);
      case 'cost': return fetchSiftoCost(env, now, fetcher);
      case 'journey': {
        const access = await fetchGeoLogKitAccess(env, now, fetcher);
        if (!access) return null;
        return fetchJourney({ ...env, GEOLOGKIT_ACCESS_TOKEN: access.accessToken,
          GEOLOGKIT_LOCATION_CONSENT: String(access.scopes.includes('geologkit:location')) }, now, fetcher);
      }
      case 'astronomy': return fetchAstronomy(env, now, fetcher);
      case 'weather': return fetchWeather(env, now, fetcher);
    }
  };
  try {
    const data = await readScene(env.DB, scene, sources[scene], now, loader);
    // An owner turning off location consent must not receive cached route data.
    if (scene === 'journey' && env.GEOLOGKIT_LOCATION_CONSENT !== 'true' && data.payload && typeof data.payload === 'object') {
      const { points: _points, routeStatus: _routeStatus, map: _map, mapStatus: _mapStatus,
        locality: _locality, ...payload } = data.payload as Record<string, unknown>;
      return json({ ...data, payload });
    }
    return sceneResponse(data, legacyWeather);
  } catch {
    return json({ error: 'temporarily_unavailable' }, 503);
  }
}

export default {
  fetch(request: Request, env: Env, _ctx: ExecutionContext) {
    return handle(request, env);
  },
};
