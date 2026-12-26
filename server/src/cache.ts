import type { D1Database } from '@cloudflare/workers-types';
import { type Envelope, type Availability, unavailable, SourceError } from './types.ts';

type Row = {json: string | null; expires_at: number; lease_until: number};
const staleLimits: Record<string, number> = {
  indoor:3600,news:3600,journey:3600,astronomy:86400,cost:3600,weather:10800,'seismic-snapshot':86400,'seismic-snapshot-v2':86400,
  earth:86400,space_weather:12*3600,'space-weather:kp':6*3600,'space-weather:forecast':24*3600,
  'space-weather:xray':3600,'space-weather:wind':3600,'space-weather:magnetic':3600,'space-weather:aurora':3*3600,
  'daily-cost':3*86400,
  'daily-fuel':7*86400,
  'daily-cpi':120*86400,
  'daily-transit-region':86400,
};

function cached(row: Row | null): Envelope<unknown> | null {
  if (!row?.json) return null;
  try { return JSON.parse(row.json) as Envelope<unknown>; } catch { return null; }
}

export async function readScene(db: D1Database, scene: string, source: string, now: Date,
                                loader: (previous?:Envelope<unknown>) => Promise<Envelope<unknown> | null>,
                                accepts?: (next:Envelope<unknown>,previous:Envelope<unknown>)=>boolean,
                                onCacheWait?: (seconds: number) => void): Promise<Envelope<unknown>> {
  const time = Math.floor(now.getTime() / 1000);
  const select = db.prepare('SELECT json, expires_at, lease_until FROM scene_cache WHERE scene=?1').bind(scene);
  let row = await select.first<Row>();
  let previous = cached(row);
  let lease: string | undefined;
  const cacheHit = row && previous && row.expires_at > time;
  const knownWait = onCacheWait && row && row.lease_until > time;
  if (!cacheHit && !knownWait) {
    const token = crypto.randomUUID();
    const acquired = await db.prepare(`INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token)
      VALUES(?1,NULL,0,?2,?3) ON CONFLICT(scene) DO UPDATE SET lease_until=?2,lease_token=?3
      WHERE scene_cache.expires_at<=?4 AND scene_cache.lease_until<=?4`).bind(scene,time+(scene === 'journey' ? 75 : 45),token,time).run();
    if (acquired.meta.changes) lease = token;
    else if (onCacheWait) {
      // A competing refresh may have finished since our SELECT, including a failure backoff.
      row = await select.first<Row>();
      previous = cached(row);
    }
  }
  const periodMatches = scene !== 'cost' || previous?.payload == null || (() => {
    const payload = previous.payload as { date?: unknown; month?: unknown };
    const date = new Date(now.getTime() + 9 * 3_600_000).toISOString().slice(0, 10);
    return payload.date === date && payload.month === date.slice(0, 7);
  })();
  const previousFreshEnough = previous?.payload != null &&
    time - Date.parse(previous.fetchedAt) / 1000 <= (scene.startsWith('jma-alerts:') ? 900 : scene==='typhoons' ? 1800 : staleLimits[scene] ?? staleLimits[scene.split(':')[0]!] ?? 0) &&
    periodMatches;
  if (row && previous && row.expires_at > time) {
    if (!periodMatches) return unavailable(source, now);
    // Only report a positive cache lifetime, never a failure backoff.
    if (previous.status === 'ok' || previous.status === 'partial') onCacheWait?.(row.expires_at - time);
    if (previous.status !== 'stale' || previousFreshEnough) return previous;
    return unavailable(source, now);
  }
  const stale = (): Envelope<unknown> => {
    if (previous && previousFreshEnough) {
      return {...previous, status: 'stale' as Availability};
    }
    return unavailable(source, now);
  };
  if (!lease) {
    if (row && row.lease_until > time) onCacheWait?.(row.lease_until - time);
    return stale();
  }
  let result: Envelope<unknown>;
  let next = time + 60;
  try {
    let fetched = await loader(previous??undefined);
    if (fetched && previous?.payload != null && accepts && !accepts(fetched,previous)) fetched = null;
    result = fetched ?? stale();
    if (fetched) {
      const expiry = Math.floor(Date.parse(fetched.expiresAt) / 1000);
      next = scene === 'cost' ? expiry : Math.max(time + 30, expiry);
    }
  } catch (error) {
    result = stale();
    if (error instanceof SourceError) next = time + (error.status === 401 || error.status === 403 ? 3600 : Math.max(60,error.retryAfter));
  }
  const body = JSON.stringify(result);
  if (new TextEncoder().encode(body).byteLength > 30_000) {
    result = unavailable(source, now);
    next = time + 60;
  }
  await db.prepare('UPDATE scene_cache SET json=?1,expires_at=?2,lease_until=0,lease_token=NULL WHERE scene=?3 AND lease_token=?4')
    .bind(JSON.stringify(result),next,scene,lease).run();
  return result;
}
