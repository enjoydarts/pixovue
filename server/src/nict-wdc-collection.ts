import type { D1Database } from '@cloudflare/workers-types';
import { NICT_WDC_INTERVAL_MINUTES, nictWdcManualSnapshot } from './nict-public-sources.ts';
import { NICT_WDC_STATIONS, type NictWdcArchiveObservation, type NictWdcStation } from './providers/nict-wdc-ionosonde.ts';
import { fetchNictWdcStation } from './providers/nict-wdc-range.ts';

export const NICT_WDC_CACHE_KEY = 'space-weather:nict-wdc';
const CONTROL_KEY = `${NICT_WDC_CACHE_KEY}:collector`;
const COLLECTION_INTERVAL_SECONDS = NICT_WDC_INTERVAL_MINUTES * 60;
const RETENTION_SECONDS = 7 * 24 * 60 * 60;
const LEASE_SECONDS = 120;
const CONTROL_RETENTION_SECONDS = 30 * 24 * 60 * 60;

export type NictWdcCollectionResult =
  | { status: 'disabled' | 'not-due' | 'busy' | 'expired' | 'stored' | 'superseded'; retryAt?: number }
  | {
    status: 'failed';
    retryAt?: number;
    stage: 'invalid_time' | 'control_read' | 'reserve' | 'station_fetch' | 'snapshot_build' | 'snapshot_write' | 'lease_release';
    station?: NictWdcStation;
    reason: string;
    responseStatus?: number;
  };

export type NictWdcArchiveSource = 'manual' | 'scheduled';
export type NictWdcBuiltEnvelope = { envelope: string; observedAt: number; expiresAt: number };

/** Build either source envelope using the same four-station snapshot format. */
export function buildNictWdcArchiveEnvelope(
  rowsByStation: ReadonlyMap<NictWdcStation, readonly NictWdcArchiveObservation[]>,
  now: number,
  source: NictWdcArchiveSource,
): NictWdcBuiltEnvelope | null {
  if (!Number.isSafeInteger(now)) return null;
  const rows = NICT_WDC_STATIONS.map((station) => rowsByStation.get(station));
  if (rows.some((stationRows) => !stationRows || stationRows.length === 0)) return null;
  const allRows = rows.flatMap((stationRows) => stationRows ?? []);
  const observedAt = source === 'scheduled'
    ? Math.max(...allRows.filter((row) => row.valueMHz !== null).map((row) => row.at))
    : Math.max(...allRows.map((row) => row.at));
  if (!Number.isSafeInteger(observedAt) || observedAt > now + 60
    || source === 'scheduled' && now - observedAt > 24 * 60 * 60) return null;

  const snapshotRowsByStation = source === 'scheduled'
    ? new Map(NICT_WDC_STATIONS.map((station) => [station,
      (rowsByStation.get(station) ?? []).filter((row) => row.at <= observedAt)]))
    : rowsByStation;
  const payload = nictWdcManualSnapshot(snapshotRowsByStation, source === 'scheduled' ? observedAt : now);
  if (!payload || payload.stations.length !== NICT_WDC_STATIONS.length
    || source === 'scheduled' && payload.stations.some((station) => station.quality !== 'valid'
      || station.observedAt === null || now - station.observedAt > 24 * 60 * 60)) return null;
  const expiresAt = observedAt + RETENTION_SECONDS;
  if (expiresAt <= now) return null;

  const envelope = {
    source: source === 'manual' ? 'nict-wdc-archive-manual' : 'nict-wdc-archive-scheduled',
    observedAt: new Date(observedAt * 1000).toISOString().replace('.000Z', 'Z'),
    fetchedAt: new Date(now * 1000).toISOString().replace('.000Z', 'Z'),
    expiresAt: new Date(expiresAt * 1000).toISOString().replace('.000Z', 'Z'),
    status: payload.stations.every((station) => station.quality === 'valid') ? 'ok' : 'partial',
    payload,
  };
  const serialized = JSON.stringify(envelope);
  if (new TextEncoder().encode(serialized).byteLength > 12 * 1024) return null;
  return { envelope: serialized, observedAt, expiresAt };
}

/** Parameterized SQL for the offline snapshot importer. Scheduled writes also check the lease token. */
export const NICT_WDC_ARCHIVE_UPSERT_SQL = `INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token)
  VALUES(?1,?2,?3,0,NULL)
  ON CONFLICT(scene) DO UPDATE SET json=excluded.json,expires_at=excluded.expires_at,lease_until=0,lease_token=NULL
  WHERE COALESCE(json_extract(scene_cache.json,'$.observedAt'),'')<=json_extract(excluded.json,'$.observedAt')`;

/**
 * Fetch each allowlisted station at most once per hourly scheduled call. The
 * caller must pass `enabled: true` only after the source policy is approved.
 */
export async function collectNictWdcArchive(
  db: D1Database,
  now: number,
  fetcher: typeof fetch = fetch,
  enabled = false,
): Promise<NictWdcCollectionResult> {
  if (!enabled) return { status: 'disabled' };
  if (!Number.isSafeInteger(now)) return { status: 'failed', stage: 'invalid_time', reason: 'invalid_epoch' };

  let stage: 'control_read' | 'reserve' | 'station_fetch' | 'snapshot_build' | 'snapshot_write' | 'lease_release' = 'control_read';
  let activeStation: NictWdcStation | undefined;
  try {
    const stateRow = await db.prepare(`SELECT CASE WHEN json_valid(json) THEN json_extract(json,'$.nextAttemptAt') END AS next_attempt_at
      FROM scene_cache WHERE scene=?1`).bind(CONTROL_KEY).first<{ next_attempt_at: number | null }>();
    const lastReservation = stateRow?.next_attempt_at ?? 0;
    if (lastReservation > now) return { status: 'not-due', retryAt: lastReservation };

    const leaseToken = crypto.randomUUID();
    const nextAttemptAt = now + COLLECTION_INTERVAL_SECONDS;
    stage = 'reserve';
    const acquired = await db.prepare(`INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token)
      VALUES(?1,?2,?3,?4,?5)
      ON CONFLICT(scene) DO UPDATE SET json=excluded.json,expires_at=excluded.expires_at,
        lease_until=excluded.lease_until,lease_token=excluded.lease_token
      WHERE scene_cache.lease_until<=?6
        AND COALESCE(CASE WHEN json_valid(scene_cache.json) THEN json_extract(scene_cache.json,'$.nextAttemptAt') END,0)<=?6`)
      .bind(CONTROL_KEY, JSON.stringify({ nextAttemptAt }), now + CONTROL_RETENTION_SECONDS,
        now + LEASE_SECONDS, leaseToken, now).run();
    if (!acquired.meta.changes) return { status: 'busy' };

    const observations = new Map<NictWdcStation, NictWdcArchiveObservation[]>();
    stage = 'station_fetch';
    for (const station of NICT_WDC_STATIONS) {
      activeStation = station;
      const result = await fetchNictWdcStation(station, now, fetcher);
      if (!result.rows) {
        const retryAt = Math.max(nextAttemptAt, now + (result.retryAfterSeconds ?? 0));
        try {
          await releaseLease(db, leaseToken, retryAt).run();
        } catch {
          return { status: 'failed', retryAt, station, stage: 'lease_release', reason: 'database_error' };
        }
        return { status: 'failed', retryAt, station, stage: 'station_fetch', ...result.failure };
      }
      observations.set(station, result.rows);
    }

    stage = 'snapshot_build';
    const built = buildNictWdcArchiveEnvelope(observations, now, 'scheduled');
    if (!built) {
      try {
        await releaseLease(db, leaseToken, nextAttemptAt).run();
      } catch {
        return { status: 'failed', retryAt: nextAttemptAt, stage: 'lease_release', reason: 'database_error' };
      }
      return { status: 'failed', retryAt: nextAttemptAt, stage: 'snapshot_build', reason: 'snapshot_not_buildable' };
    }

    const snapshotSql = db.prepare(`INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token)
      SELECT ?1,?2,?3,0,NULL WHERE EXISTS(SELECT 1 FROM scene_cache WHERE scene=?4 AND lease_token=?5)
      ON CONFLICT(scene) DO UPDATE SET json=excluded.json,expires_at=excluded.expires_at,lease_until=0,lease_token=NULL
      WHERE EXISTS(SELECT 1 FROM scene_cache WHERE scene=?4 AND lease_token=?5)
        AND NOT EXISTS (
          SELECT 1
          FROM json_each(CASE WHEN json_valid(scene_cache.json) THEN scene_cache.json ELSE '{}' END,'$.payload.stations') AS saved
          JOIN json_each(excluded.json,'$.payload.stations') AS incoming
            ON json_extract(saved.value,'$.station')=json_extract(incoming.value,'$.station')
          WHERE json_extract(saved.value,'$.observedAt')>json_extract(incoming.value,'$.observedAt')
        )`)
      .bind(NICT_WDC_CACHE_KEY, built.envelope, built.expiresAt, CONTROL_KEY, leaseToken);
    stage = 'snapshot_write';
    const [snapshotResult, controlResult] = await db.batch([snapshotSql, releaseLease(db, leaseToken, nextAttemptAt)]);
    if (!controlResult.meta.changes) return { status: 'busy' };
    return snapshotResult.meta.changes ? { status: 'stored', retryAt: nextAttemptAt } : { status: 'superseded', retryAt: nextAttemptAt };
  } catch {
    // Do not leak provider exception text or response content into telemetry.
    const reason = stage === 'station_fetch' ? 'fetch_error'
      : stage === 'snapshot_build' ? 'snapshot_build_error'
        : 'database_error';
    return { status: 'failed', stage, reason,
      ...(stage === 'station_fetch' && activeStation ? { station: activeStation } : {}),
      ...(stage === 'reserve' || stage === 'station_fetch' || stage === 'snapshot_build' || stage === 'snapshot_write'
        ? { retryAt: now + COLLECTION_INTERVAL_SECONDS } : {}) };
  }
}

function releaseLease(db: D1Database, leaseToken: string, nextAttemptAt: number) {
  return db.prepare(`UPDATE scene_cache SET json=?1,expires_at=?2,lease_until=0,lease_token=NULL
    WHERE scene=?3 AND lease_token=?4`)
    .bind(JSON.stringify({ nextAttemptAt }), nextAttemptAt + CONTROL_RETENTION_SECONDS, CONTROL_KEY, leaseToken);
}
