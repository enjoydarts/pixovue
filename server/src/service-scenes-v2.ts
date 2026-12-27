import type { D1Database } from '@cloudflare/workers-types';
import { fixture } from './fixture.ts';
import { withSiftoCostHistory } from './sifto-cost-history.ts';
import { peekPersonalScene, personalSceneScope, readPersonalScene } from './personal-scene-cache.ts';
import { fetchGeoLogKitAccess, type GeoLogKitAuthEnv } from './providers/geologkit-auth.ts';
import { fetchJourneyElevation, fetchJourneyExtras, fetchJourneyRollup, journeyElevationDate,
  projectJourneyV1, type JourneyEnv } from './providers/journey.ts';
import { readMyInfra, type MyInfraEnv } from './providers/my-infra.ts';
import { fetchSiftoCostRollup, projectCostV1, siftoCostOrigin, type SiftoCostEnv } from './providers/sifto-cost.ts';
import type { JourneyV2Payload } from './providers/v2-contracts.ts';
import { unavailable, SourceError, type Envelope } from './types.ts';
import { costV2Fixture, journeyElevationV2Fixture, journeyV2Fixture, myInfraV2Fixture } from './v2-fixtures.ts';

type Scene = 'journey' | 'cost' | 'journey_elevation' | 'my_infra';
type SceneEnv = GeoLogKitAuthEnv & JourneyEnv & SiftoCostEnv & MyInfraEnv & {
  GEOLOGKIT_ENABLED?: string; MODE?: string;
};
const journeyScene = 'journey-v2-private';

async function journeyAuthority(env: SceneEnv & { DB: D1Database }, now: Date, fetcher: typeof fetch,
  detail = false): Promise<{ scoped: JourneyEnv & { DB: D1Database }; scope: string } | null> {
  const access = await fetchGeoLogKitAccess(env, now, fetcher);
  if (!access?.scopes.includes('geologkit:read')) return null;
  const location = env.GEOLOGKIT_LOCATION_CONSENT === 'true' && access.scopes.includes('geologkit:location');
  const scoped = { ...env, GEOLOGKIT_ACCESS_TOKEN: access.accessToken, GEOLOGKIT_LOCATION_CONSENT: String(location) };
  const scope = await personalSceneScope(['geo-log-kit-journey-v2', env.GEOLOGKIT_MCP_URL ?? 'https://api.geologkit.com/mcp',
    env.GEOLOGKIT_CLIENT_ID, env.GEOLOGKIT_DEVICE_ID, env.GEOLOGKIT_TOKEN_SEAL_KEY, env.GEOLOGKIT_REFRESH_TOKEN,
    env.GEOLOGKIT_CONSENT_GENERATION, location, detail ? null : env.GEOLOGKIT_MAP_ENABLED === 'true']);
  return { scoped, scope };
}

export async function authorizedJourneyMap(id: string, env: SceneEnv & { DB: D1Database }, now: Date, fetcher: typeof fetch): Promise<boolean> {
  const authority = await journeyAuthority(env, now, fetcher);
  if (!authority || authority.scoped.GEOLOGKIT_LOCATION_CONSENT !== 'true') return false;
  const data = await peekPersonalScene<JourneyV2Payload>(env.DB, journeyScene, authority.scope, now);
  return data?.payload?.map?.id === id;
}

type SceneResponse = { status: number; body: Envelope<unknown> | { error: string } };
const success = (body: Envelope<unknown>): SceneResponse => ({ status: 200, body });
const error = (status: number, message: string): SceneResponse => ({ status, body: { error: message } });

export async function serviceSceneResponse(url: URL, env: SceneEnv, now: Date, fetcher: typeof fetch): Promise<SceneResponse | null> {
  const match = /^\/v([12])\/pixovue\/scenes\/(journey|cost|journey_elevation|my_infra)$/.exec(url.pathname);
  if (!match) return null;
  const v2 = match[1] === '2', scene = match[2] as Scene;
  if (!v2 && (url.search || scene === 'journey_elevation' || scene === 'my_infra')) return error(404, 'not_found');
  const query = [...url.searchParams];
  const extras = scene === 'journey' && query.length === 1 && query[0]?.[0] === 'extras' && query[0]?.[1] === '1';
  const elevation = scene === 'journey_elevation';
  const elevationDate = elevation ? journeyElevationDate(url.searchParams.get('date'), now) : null;
  if ((query.length && !extras && !(elevation && query.length === 1 && query[0]?.[0] === 'date')) ||
      (elevation && !elevationDate)) return error(400, 'bad_query');
  if (env.MODE === 'fixture') {
    if (!v2 && (scene === 'journey' || scene === 'cost')) return success(fixture(scene, now) ?? unavailable(scene === 'journey' ? 'geologkit' : 'sifto', now));
    switch (scene) {
      case 'journey': return success(journeyV2Fixture(now, extras));
      case 'cost': return success(costV2Fixture(now));
      case 'my_infra': return success(myInfraV2Fixture(now));
      case 'journey_elevation': return success(journeyElevationV2Fixture(now, elevationDate!));
    }
  }

  if (scene === 'my_infra') return success(await readMyInfra(env, now));
  const source = scene === 'cost' ? 'sifto' : 'geologkit';
  const notAvailable = () => success(unavailable(source, now));
  if (scene === 'cost' ? !env.SIFTO_COST_READ_TOKEN : env.GEOLOGKIT_ENABLED !== 'true') return notAvailable();
  if (elevation && env.GEOLOGKIT_LOCATION_CONSENT !== 'true')
    return success(await fetchJourneyElevation(env, now, elevationDate!, fetcher) ?? unavailable(source, now));
  if (!env.DB) return error(503, 'cache_not_configured');
  const db = env.DB;

  try {
    if (scene === 'cost') {
      const scope = await personalSceneScope(['sifto-cost-v2', siftoCostOrigin(env), env.SIFTO_COST_READ_TOKEN]);
      const data = await readPersonalScene(db, 'cost-v2-private', scope, source, now, async () => {
        const fetched = await fetchSiftoCostRollup(env, now, fetcher);
        if (!fetched?.payload) return fetched;
        try { return await withSiftoCostHistory(db, scope, fetched); } catch { return fetched; }
      });
      return success(v2 ? data : projectCostV1(data));
    }
    const authority = await journeyAuthority({ ...env, DB: db }, now, fetcher, elevation);
    if (!authority) return notAvailable();
    const { scoped, scope } = authority;
    if (elevation) {
      if (scoped.GEOLOGKIT_LOCATION_CONSENT !== 'true')
        return success(await fetchJourneyElevation(scoped, now, elevationDate!, fetcher) ?? unavailable(source, now));
      return success(await readPersonalScene(db, 'journey-elevation-v2-private', `${scope}:${elevationDate}`,
        source, now, () => fetchJourneyElevation(scoped, now, elevationDate!, fetcher)));
    }
    const data = await readPersonalScene(db, journeyScene, scope, source, now, () => fetchJourneyRollup(scoped, now, fetcher));
    if (!v2) return success(projectJourneyV1(data));
    if (!data.payload) return success(data);
    const { extras: _summary, ...payload } = data.payload;
    // Preserve evidence for zero distance vs no fix, even when all additional
    // reads are disabled. This is the same trip summary used to build v1.
    if (!extras) return success(data);
    const requested = await fetchJourneyExtras(scoped, scope, now, data.payload, fetcher);
    return success({ ...data, payload: { ...payload, extras: requested } });
  } catch (failure) {
    if (failure instanceof SourceError) return notAvailable();
    return error(503, 'temporarily_unavailable');
  }
}
