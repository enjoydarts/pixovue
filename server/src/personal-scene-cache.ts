import type { D1Database } from '@cloudflare/workers-types';
import { readScopedScene } from './scoped-cache.ts';
import { type Envelope, unavailable } from './types.ts';

/** Keys and rows never contain clear-text credentials, owner IDs or device IDs. */
export async function personalSceneScope(parts: readonly unknown[]): Promise<string> {
  const bytes = new TextEncoder().encode(JSON.stringify(parts));
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
  return [...digest].map(value => value.toString(16).padStart(2, '0')).join('');
}

export async function readPersonalScene<T>(
  db: D1Database, scene: string, scope: string, source: string, now: Date,
  load: (previous: Envelope<T> | null) => Promise<Envelope<T> | null>, minimumIntervalSeconds = 0,
): Promise<Envelope<T>> {
  const result = await readScopedScene(db, scene, scope, source, now,
    previous => load(previous as Envelope<T> | null), { maxStaleSeconds: -1, retryBackoff: true, minimumIntervalSeconds });
  // The retry lease may live beyond the data TTL. A private payload never does.
  if (Date.parse(result.expiresAt) <= now.getTime() || result.status === 'stale') return unavailable(source, now);
  return result as Envelope<T>;
}

/** Check an existing private reference without starting a scene refresh. */
export async function peekPersonalScene<T>(db: D1Database, scene: string, scope: string, now: Date): Promise<Envelope<T> | null> {
  const row = await db.prepare('SELECT json FROM scene_scoped_cache WHERE scene=?1 AND scope_key=?2 AND expires_at>?3')
    .bind(scene, scope, Math.floor(now.getTime() / 1000)).first<{ json: string | null }>();
  if (!row?.json) return null;
  const data = JSON.parse(row.json) as Envelope<T>;
  return Date.parse(data.expiresAt) > now.getTime() && data.status !== 'stale' ? data : null;
}
