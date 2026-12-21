import type { D1Database } from '@cloudflare/workers-types';

const rollingWindow = 31 * 86400;

/** Reserve a request before dispatch. Only timestamps and cooldowns are stored. */
export async function reserveTraffic(db: D1Database, now: number, interval: number, limit: number): Promise<{allowed: boolean; nextAt: number}> {
  if (!Number.isSafeInteger(now) || !Number.isSafeInteger(interval) || interval < 1800 ||
      !Number.isSafeInteger(limit) || limit < 1 || limit > 2500) throw new Error('invalid traffic budget');
  const date = new Date(now * 1000);
  const monthStart = Math.floor(Date.UTC(date.getUTCFullYear(), date.getUTCMonth(), 1) / 1000);
  const monthEnd = Math.floor(Date.UTC(date.getUTCFullYear(), date.getUTCMonth() + 1, 1) / 1000);
  const windowStart = now - rollingWindow;
  // SQLite evaluates and writes this single guarded INSERT atomically, including across isolates.
  const result = await db.prepare(`INSERT OR IGNORE INTO traffic_dispatches(dispatched_at)
    SELECT ?1 WHERE (SELECT cooldown_until FROM traffic_budget WHERE id=1) <= ?1
      AND NOT EXISTS (SELECT 1 FROM traffic_dispatches WHERE dispatched_at > ?2 AND auth_rejected=0)
      AND (SELECT COUNT(*) FROM traffic_dispatches WHERE dispatched_at >= ?3 AND dispatched_at < ?4) < ?5
      AND (SELECT COUNT(*) FROM traffic_dispatches WHERE dispatched_at >= ?6) < ?5`)
    .bind(now, now - interval, monthStart, monthEnd, limit, windowStart).run();
  if (result.meta.changes === 1) {
    await db.prepare(`DELETE FROM traffic_dispatches WHERE dispatched_at IN
      (SELECT dispatched_at FROM traffic_dispatches WHERE dispatched_at < ?1 ORDER BY dispatched_at LIMIT 500)`)
      .bind(Math.min(windowStart, monthStart)).run();
    return { allowed: true, nextAt: now + interval };
  }
  const row = await db.prepare(`SELECT MAX(cooldown_until,
    COALESCE((SELECT MAX(dispatched_at + ?1) FROM traffic_dispatches WHERE auth_rejected=0), 0),
    CASE WHEN (SELECT COUNT(*) FROM traffic_dispatches WHERE dispatched_at >= ?2 AND dispatched_at < ?3) >= ?4 THEN ?3 ELSE 0 END,
    COALESCE((SELECT dispatched_at + ?5 + 1 FROM traffic_dispatches WHERE dispatched_at >= ?6
      ORDER BY dispatched_at DESC LIMIT 1 OFFSET ?7), 0), ?8) AS nextAt FROM traffic_budget WHERE id=1`)
    .bind(interval, monthStart, monthEnd, limit, rollingWindow, windowStart, limit - 1, now + 1).first<{nextAt: number}>();
  return { allowed: false, nextAt: row?.nextAt ?? now + interval };
}

export async function deferTraffic(db: D1Database, until: number): Promise<void> {
  if (!Number.isSafeInteger(until)) throw new Error('invalid traffic cooldown');
  await db.prepare('UPDATE traffic_budget SET cooldown_until=MAX(cooldown_until, ?1) WHERE id=1').bind(until).run();
}

/** Rejected credentials still consume budget. An operator can resume after
 * correction without waiting for the normal successful-request interval. */
export async function recordTrafficAuthFailure(db: D1Database, dispatchedAt: number): Promise<void> {
  await deferTraffic(db, dispatchedAt + 86400);
  await db.prepare('UPDATE traffic_dispatches SET auth_rejected=1 WHERE dispatched_at=?1').bind(dispatchedAt).run();
}
