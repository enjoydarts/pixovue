import type { D1Database, ExecutionContext } from '@cloudflare/workers-types';
import { fetchIndoor } from './providers/indoor.ts';
import { fetchNews } from './providers/news.ts';
import { fetchSiftoCost } from './providers/sifto-cost.ts';
import { fetchJourney } from './providers/journey.ts';
import { fetchGeoLogKitAccess, type GeoLogKitAuthEnv } from './providers/geologkit-auth.ts';
import { fetchAstronomy } from './providers/astronomy.ts';
import { fetchWeather } from './providers/weather.ts';
import { readScene } from './cache.ts';
import { readJourneyMap } from './map-cache.ts';
import { fixture } from './fixture.ts';
import { requestJson, SourceError, unavailable, type Envelope } from './types.ts';

export type Env = Parameters<typeof fetchIndoor>[0] & Parameters<typeof fetchNews>[0] &
  Parameters<typeof fetchSiftoCost>[0] &
  Parameters<typeof fetchJourney>[0] & Parameters<typeof fetchAstronomy>[0] & Parameters<typeof fetchWeather>[0] & GeoLogKitAuthEnv & {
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
  return ['/v1/board', '/v1/favorites/summary', '/v1/traffic', '/v1/traffic/incidents'].includes(path) ||
    /^\/v1\/favorites\/[A-Z0-9][A-Z0-9._-]{0,31}\.[A-Z0-9]{2,8}$/.test(path);
}

async function proxyMiruba(url: URL, env: Env, fetcher: typeof fetch): Promise<Response> {
  if (url.search) {
    const profile = url.searchParams.get('profile');
    if (!['/v1/traffic', '/v1/traffic/incidents'].includes(url.pathname) ||
        Array.from(url.searchParams.keys()).length !== 1 || !profile || !/^[-a-z0-9]{1,32}$/.test(profile)) {
      return json({ error: 'bad_query' }, 400);
    }
  }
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
