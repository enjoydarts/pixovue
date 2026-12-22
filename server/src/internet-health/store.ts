import type { D1Database,D1PreparedStatement } from '@cloudflare/workers-types';
import { isoSeconds, unavailable, type Envelope } from '../types.ts';
import { validatePayload, type InternetHealthPayload } from './contract.ts';

const DAY = 86_400;
const STALE_AFTER = 1_800;
const LEASE_SECONDS = 90;
type SnapshotRow = { window_end: number; fetched_at: number; payload_json: string };
type JobRow = { job_key: string; window_end: number; shard: number; owner: string | null; attempts: number };

export type ClaimedJob = JobRow & { owner: string };

export async function readAtlasSnapshot(db: D1Database, now: Date): Promise<Envelope<InternetHealthPayload>> {
  const seconds = Math.floor(now.getTime() / 1000);
  const row = await db.prepare('SELECT window_end,fetched_at,payload_json FROM atlas_snapshot WHERE id=1').first<SnapshotRow>();
  if (!row) return unavailable('ripe-atlas', now);
  let value: unknown;
  try { value = JSON.parse(row.payload_json); } catch { return unavailable('ripe-atlas', now); }
  if (!validatePayload(value) || value.synthetic || value.windowEnd !== isoSeconds(new Date(row.window_end * 1000))
      || row.fetched_at < row.window_end || row.fetched_at > seconds) return unavailable('ripe-atlas', now);
  if (seconds > row.window_end + 7200) return unavailable('ripe-atlas', now);
  const fresh = seconds <= row.window_end + STALE_AFTER;
  const partial = value.countries.some(country => [country.v4, country.v6].some(region => region === null || region.q !== 1));
  const windowEnd = isoSeconds(new Date(row.window_end * 1000));
  return {
    source: 'ripe-atlas', observedAt: windowEnd,
    fetchedAt: isoSeconds(new Date(row.fetched_at * 1000)),
    expiresAt: isoSeconds(new Date((row.window_end + STALE_AFTER) * 1000)),
    status: fresh ? partial ? 'partial' : 'ok' : 'stale', payload: value,
  };
}

export async function claimJob(db: D1Database, jobKey: string, windowEnd: number, shard: number, now: number): Promise<ClaimedJob | null> {
  const owner = crypto.randomUUID();
  await db.prepare(`INSERT INTO atlas_jobs(job_key,window_end,shard,lease_until,owner,state,next_due,attempts)
    VALUES(?1,?2,?3,0,NULL,'due',?4,0) ON CONFLICT(job_key) DO NOTHING`).bind(jobKey, windowEnd, shard, now).run();
  const result = await db.prepare(`UPDATE atlas_jobs SET lease_until=?2,owner=?3,state='leased',attempts=attempts+1
    WHERE job_key=?1 AND next_due<=?4 AND (state IN ('due','failed') OR (state='leased' AND lease_until<=?4))`).bind(jobKey, now + LEASE_SECONDS, owner, now).run();
  if (!result.meta.changes) return null;
  const row = await db.prepare('SELECT job_key,window_end,shard,owner,attempts FROM atlas_jobs WHERE job_key=?1').bind(jobKey).first<JobRow>();
  return row?.owner === owner ? { ...row, owner } : null;
}

export async function completeJob(db: D1Database, job: ClaimedJob, now: number): Promise<boolean> {
  const result = await completeJobStatement(db,job,now).run();
  return result.meta.changes === 1;
}

export function completeJobStatement(db:D1Database,job:ClaimedJob,now:number):D1PreparedStatement {
  return db.prepare(`UPDATE atlas_jobs SET state='done',next_due=?3
    WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?4`).bind(job.job_key,job.owner,now,now);
}

export async function deferJob(db: D1Database, job: ClaimedJob, now: number, delay: number, failure: string): Promise<void> {
  await db.prepare(`UPDATE atlas_jobs SET state='due',owner=NULL,lease_until=0,next_due=?3,last_error=?4
    WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?5`).bind(job.job_key, job.owner, now + Math.max(60, delay), failure.slice(0, 40),now).run();
}

export async function publishSnapshot(db: D1Database, windowEnd: number, fetchedAt: number, payload: InternetHealthPayload,
  fence: { jobKey: string; owner: string }): Promise<boolean> {
  if (!validatePayload(payload)||payload.synthetic||payload.windowEnd!==isoSeconds(new Date(windowEnd*1000))||fetchedAt<windowEnd) throw new Error('invalid Atlas snapshot');
  const serialized = JSON.stringify(payload);
  if (new TextEncoder().encode(serialized).byteLength > 30_000) throw new Error('Atlas snapshot exceeds byte cap');
  const result = await db.prepare(`INSERT INTO atlas_snapshot(id,window_end,revision,fetched_at,payload_json)
    SELECT 1,?1,1,?2,?3 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?4 AND owner=?5 AND state IN ('leased','done') AND lease_until>?2)
    ON CONFLICT(id) DO UPDATE SET window_end=excluded.window_end,
    revision=atlas_snapshot.revision+1,fetched_at=excluded.fetched_at,payload_json=excluded.payload_json
    WHERE atlas_snapshot.window_end<excluded.window_end`).bind(windowEnd, fetchedAt, serialized, fence.jobKey, fence.owner).run();
  return result.meta.changes === 1;
}

export async function atlasCircuit(db: D1Database, now: number): Promise<number> {
  const row = await db.prepare('SELECT circuit_until FROM atlas_control WHERE id=1').first<{ circuit_until: number }>();
  return Math.max(0, (row?.circuit_until ?? 0) - now);
}

export async function recordAtlasFailure(db: D1Database, now: number, delay: number, reason: string,job:ClaimedJob): Promise<void> {
  await db.prepare(`INSERT INTO atlas_control(id,circuit_until,failures,last_error,last_attempt)
    SELECT 1,?1,1,?2,?3 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?4 AND owner=?5 AND state='leased' AND lease_until>?3)
    ON CONFLICT(id) DO UPDATE SET failures=atlas_control.failures+1,
    circuit_until=MAX(atlas_control.circuit_until,?1),last_error=?2,last_attempt=?3
    WHERE atlas_control.last_attempt<=?3`).bind(now + Math.max(900, delay), reason.slice(0, 40), now,job.job_key,job.owner).run();
}

export async function clearAtlasFailure(db: D1Database, now: Date,job:ClaimedJob): Promise<void> {
  await db.prepare(`UPDATE atlas_control SET circuit_until=0,failures=0,last_error=NULL,last_attempt=?1
    WHERE id=1 AND last_attempt<=?1 AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?2 AND owner=?3 AND state='done' AND lease_until>?1)`)
    .bind(Math.floor(now.getTime() / 1000),job.job_key,job.owner).run();
}

/** Conservatively reserves this tick's maximum request plan from the monthly GET budget. */
export async function reserveAtlasTick(db:D1Database,now:number):Promise<boolean>{
  const month=new Date(now*1000).toISOString().slice(0,7);
  await db.prepare(`INSERT INTO atlas_control(id,circuit_until,failures,last_error,last_attempt,month_key,month_calls,month_rows_read_est,month_rows_written_est)
    VALUES(1,0,0,NULL,?1,?2,0,0,0) ON CONFLICT(id) DO NOTHING`).bind(now,month).run();
  const result=await db.prepare(`UPDATE atlas_control SET month_calls=CASE WHEN month_key=?1 THEN month_calls+15 ELSE 15 END,
      month_rows_read_est=CASE WHEN month_key=?1 THEN month_rows_read_est+5000 ELSE 5000 END,
      month_rows_written_est=CASE WHEN month_key=?1 THEN month_rows_written_est+400 ELSE 400 END,
      month_key=?1,last_attempt=?2,last_error=NULL
    WHERE id=1 AND (month_key IS NULL OR month_key!=?1 OR (month_calls+15<=138240 AND month_rows_read_est+5000<=50000000
      AND month_rows_written_est+400<=5000000))`).bind(month,now).run();
  if(result.meta.changes===1)return true;
  await db.prepare("UPDATE atlas_control SET last_error='monthly-budget',last_attempt=?1 WHERE id=1").bind(now).run();
  return false;
}

/** Reserve additional conservative D1 row writes before a large cohort replacement. */
export async function reserveAtlasExtraWrites(db:D1Database,now:number,extra:number):Promise<boolean>{
  if(!Number.isSafeInteger(extra)||extra<0)return false;
  if(extra===0)return true;
  const month=new Date(now*1000).toISOString().slice(0,7);
  const result=await db.prepare(`UPDATE atlas_control SET month_rows_written_est=month_rows_written_est+?2
    WHERE id=1 AND month_key=?1 AND month_rows_written_est+?2<=5000000`).bind(month,extra).run();
  return result.meta.changes===1;
}

export async function pruneAtlas(db: D1Database, now: Date): Promise<void> {
  const cutoff = Math.floor(now.getTime() / 1000) - 42 * DAY;
  // Bound each scheduled invocation's delete work.
  await db.prepare(`DELETE FROM atlas_windows WHERE rowid IN (SELECT rowid FROM atlas_windows WHERE window_end<?1 LIMIT 48)`).bind(cutoff).run();
  await db.prepare(`DELETE FROM atlas_jobs WHERE rowid IN (SELECT rowid FROM atlas_jobs WHERE next_due<?1 AND state!='leased' LIMIT 4)`).bind(Math.floor(now.getTime() / 1000) - 7 * DAY).run();
  await db.prepare(`DELETE FROM atlas_cohort WHERE rowid IN (SELECT rowid FROM atlas_cohort WHERE metadata_at<?1 LIMIT 4)`).bind(Math.floor(now.getTime() / 1000) - 2 * DAY).run();
  await db.prepare(`DELETE FROM atlas_baselines WHERE rowid IN (SELECT rowid FROM atlas_baselines WHERE computed_at<?1 LIMIT 4)`).bind(cutoff).run();
  await db.prepare(`DELETE FROM atlas_region_state WHERE rowid IN (SELECT rowid FROM atlas_region_state WHERE last_window<?1 LIMIT 4)`).bind(cutoff).run();
}

export async function persistedCohort(db: D1Database, country: string, af: 4 | 6) {
  return db.prepare(`SELECT probe_id,asn,metadata_at,version FROM atlas_cohort
    WHERE country=?1 AND af=?2 ORDER BY probe_id`).bind(country, af)
    .all<{ probe_id: number; asn: number; metadata_at: number; version: string }>();
}
