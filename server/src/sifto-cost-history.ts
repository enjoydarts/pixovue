import type { D1Database } from '@cloudflare/workers-types';
import type { CostV2Payload } from './providers/v2-contracts.ts';
import type { Envelope } from './types.ts';

/** Each row is the last actual observation within a JST day, never a finalized total. */
export async function withSiftoCostHistory(db: D1Database, scope: string, data: Envelope<CostV2Payload>): Promise<Envelope<CostV2Payload>> {
  const payload = data.payload;
  if (!payload) return data;
  const observed = data.observedAt ? Math.floor(Date.parse(data.observedAt) / 1000) : NaN;
  if (!Number.isFinite(observed)) return data;
  const first = new Date(Date.parse(payload.date + 'T00:00:00Z') - 14 * 86400_000).toISOString().slice(0, 10);
  await db.prepare(`INSERT INTO sifto_cost_observations(scope_key,date,observed_at,usd,calls) VALUES(?1,?2,?3,?4,?5)
    ON CONFLICT(scope_key,date) DO UPDATE SET observed_at=excluded.observed_at,usd=excluded.usd,calls=excluded.calls
    WHERE excluded.observed_at>sifto_cost_observations.observed_at`)
    .bind(scope,payload.date,observed,payload.todayUsd,payload.todayCalls).run();

  const rows = await db.prepare('SELECT date,usd,calls FROM sifto_cost_observations WHERE scope_key=?1 AND date>=?2 AND date<?3 ORDER BY date')
    .bind(scope,first,payload.date).all<{date:string;usd:number;calls:number}>();
  const days = new Map(payload.days.map(day => [day.date, day]));
  for (const row of rows.results) {
    const existing = days.get(row.date);
    if (!existing?.complete && existing?.usd == null)
      days.set(row.date, { date:row.date, usd:row.usd, calls:row.calls, complete:false, source:"observation" });
  }
  return { ...data, payload: { ...payload, days:[...days.values()].sort((a,b)=>a.date.localeCompare(b.date)) } };
}

/** Daily cleanup also runs after the integration is disabled. */
export async function pruneSiftoCostHistory(db: D1Database, now: Date): Promise<void> {
  const jstDate = new Date(now.getTime() + 9 * 3600_000).toISOString().slice(0,10);
  const first = new Date(Date.parse(jstDate + 'T00:00:00Z') - 14 * 86400_000).toISOString().slice(0,10);
  await db.prepare('DELETE FROM sifto_cost_observations WHERE date<?1').bind(first).run();
}
