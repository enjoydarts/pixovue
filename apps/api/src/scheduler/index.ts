import type { D1Database, KVNamespace } from '@cloudflare/workers-types';
import { createFixtureMetrics } from '@pixovue/domain';
import { persistAlerts } from './alerts.js';
import { ConfigSchema } from '@pixovue/contracts';
import { fetchOpenMeteo } from '../providers/open-meteo.js';
import {
  isOpenMeteo,
  openMeteoLimits,
  providerAvailable,
  weatherLocation,
  weatherLocationKey,
} from '../providers/policy.js';

export interface ScheduledEnv {
  DB: D1Database;
  SNAPSHOTS: KVNamespace;
  FIXTURE_MODE?: string;
  OPEN_METEO_ENABLED?: string;
}

export async function claimProvider(
  db: D1Database,
  providerId: string,
  now: string,
  owner: string,
) {
  const until = new Date(Date.parse(now) + 90_000).toISOString();
  const result = await db
    .prepare(
      `UPDATE providers SET lease_until=?,lease_owner=?,generation=generation+1 WHERE id=? AND enabled=1 AND (next_due_at IS NULL OR next_due_at<=?) AND (lease_until IS NULL OR lease_until<=?)`,
    )
    .bind(until, owner, providerId, now, now)
    .run();
  if (!result.meta.changes) return null;
  const row = await db
    .prepare(
      'SELECT generation,interval_sec FROM providers WHERE id=? AND lease_owner=?',
    )
    .bind(providerId, owner)
    .first<{ generation: number; interval_sec: number }>();
  return row
    ? {
        providerId,
        owner,
        generation: row.generation,
        intervalSec: row.interval_sec,
        leaseUntil: until,
      }
    : null;
}

export async function reserveQuota(
  db: D1Database,
  providerId: string,
  now: string,
  limit: number,
) {
  const day = now.slice(0, 10);
  const result = await db
    .prepare(
      'INSERT INTO provider_usage_daily(provider_id,day_utc,calls,units,failures) VALUES(?,?,1,1,0) ON CONFLICT(provider_id,day_utc) DO UPDATE SET calls=calls+1,units=units+1 WHERE calls<?',
    )
    .bind(providerId, day, limit)
    .run();
  return result.meta.changes === 1;
}

export async function runScheduled(env: ScheduledEnv, scheduledTime: number) {
  const fixture = env.FIXTURE_MODE === 'true';
  if (!fixture && env.OPEN_METEO_ENABLED !== 'true') return;
  const now = new Date(scheduledTime).toISOString();
  const due = await env.DB.prepare(
    "SELECT id FROM providers WHERE enabled=1 AND (next_due_at IS NULL OR next_due_at<=?) AND (CASE WHEN ?=1 THEN id LIKE 'fixture.%' ELSE id IN ('open-meteo-weather','open-meteo-aqi') END) ORDER BY next_due_at LIMIT 3",
  )
    .bind(now, Number(fixture))
    .all<{ id: string }>();
  let changed = false;
  for (const { id } of due.results) {
    if (!providerAvailable(env, id)) continue;
    const owner = crypto.randomUUID();
    const lease = await claimProvider(env.DB, id, now, owner);
    if (!lease) continue;
    const currentConfig = fixture
      ? null
      : await env.DB.prepare('SELECT json FROM app_config WHERE key=?')
          .bind('main')
          .first<{ json: string }>();
    const config = currentConfig
      ? ConfigSchema.safeParse(JSON.parse(currentConfig.json))
      : null;
    const location = config?.success ? weatherLocation(config.data) : null;
    if (!fixture && !location) {
      await env.DB.prepare(
        'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL WHERE id=? AND lease_owner=? AND generation=?',
      )
        .bind(
          new Date(scheduledTime + lease.intervalSec * 1000).toISOString(),
          id,
          owner,
          lease.generation,
        )
        .run();
      continue;
    }
    const quota = await env.DB.prepare(
      'SELECT daily_quota FROM providers WHERE id=?',
    )
      .bind(id)
      .first<{ daily_quota: number }>();
    const limit = isOpenMeteo(id)
      ? Math.min(
          quota?.daily_quota ?? openMeteoLimits[id].dailyQuota,
          openMeteoLimits[id].dailyQuota,
        )
      : (quota?.daily_quota ?? 1000);
    if (!(await reserveQuota(env.DB, id, now, limit))) {
      await env.DB.prepare(
        'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL WHERE id=? AND lease_owner=? AND generation=?',
      )
        .bind(`${now.slice(0, 10)}T23:59:59.999Z`, id, owner, lease.generation)
        .run();
      continue;
    }
    const started = Date.now();
    try {
      const metrics = fixture
        ? createFixtureMetrics(new Date(now)).filter((metric) =>
            id === 'fixture.weather'
              ? metric.id.startsWith('weather.') ||
                metric.id.startsWith('indoor.')
              : id === 'fixture.development'
                ? metric.id.startsWith('sifto.') || metric.id.startsWith('cf.')
                : !metric.id.startsWith('weather.') &&
                  !metric.id.startsWith('indoor.') &&
                  !metric.id.startsWith('sifto.') &&
                  !metric.id.startsWith('cf.'),
          )
        : isOpenMeteo(id) && location && config?.success
          ? (await fetchOpenMeteo(id, location, new Date(now))).map(
              (metric) => ({
                ...metric,
                extra: {
                  ...metric.extra,
                  locationKey: weatherLocationKey(config.data),
                },
              }),
            )
          : [];
      const metricWrites = metrics.length
        ? await env.DB.batch(
            metrics.map((metric) =>
              env.DB.prepare(
                'INSERT INTO latest_metrics(id,provider_id,json,fetched_at,generation) SELECT ?,?,?,?,? WHERE EXISTS(SELECT 1 FROM providers WHERE id=? AND lease_owner=? AND generation=? AND lease_until>?) ON CONFLICT(id) DO UPDATE SET provider_id=excluded.provider_id,json=excluded.json,fetched_at=excluded.fetched_at,generation=excluded.generation WHERE excluded.generation>latest_metrics.generation',
              ).bind(
                metric.id,
                id,
                JSON.stringify(metric),
                now,
                lease.generation,
                id,
                owner,
                lease.generation,
                new Date().toISOString(),
              ),
            ),
          )
        : [];
      const result = await env.DB.prepare(
        'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL,fail_count=0 WHERE id=? AND lease_owner=? AND generation=?',
      )
        .bind(
          new Date(scheduledTime + lease.intervalSec * 1000).toISOString(),
          id,
          owner,
          lease.generation,
        )
        .run();
      if (result.meta.changes) {
        changed ||= metricWrites.some((item) => item.meta.changes > 0);
        await env.DB.prepare(
          'INSERT INTO provider_runs(id,provider_id,started_at,ended_at,outcome,calls,rows_read,rows_written) VALUES(?,?,?,?,?,?,?,?)',
        )
          .bind(
            crypto.randomUUID(),
            id,
            now,
            new Date().toISOString(),
            'success',
            1,
            metricWrites.reduce(
              (total, item) => total + item.meta.rows_read,
              0,
            ) + result.meta.rows_read,
            metricWrites.reduce(
              (total, item) => total + item.meta.rows_written,
              0,
            ) + result.meta.rows_written,
          )
          .run();
      }
    } catch (error) {
      const message = error instanceof Error ? error.message : '';
      const errorCode =
        error instanceof Error && error.name === 'ZodError'
          ? 'invalid_response'
          : message === 'Open-Meteo request timed out'
            ? 'timeout'
            : message === 'Open-Meteo request failed'
              ? 'upstream_http_error'
              : message === 'Open-Meteo response could not be read'
                ? 'transport_error'
                : 'collection_failed';
      const result = await env.DB.prepare(
        'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL,fail_count=fail_count+1 WHERE id=? AND lease_owner=? AND generation=?',
      )
        .bind(
          new Date(
            scheduledTime + (fixture ? 60 : lease.intervalSec) * 1000,
          ).toISOString(),
          id,
          owner,
          lease.generation,
        )
        .run();
      if (result.meta.changes)
        await env.DB.batch([
          env.DB.prepare(
            'UPDATE provider_usage_daily SET failures=failures+1 WHERE provider_id=? AND day_utc=?',
          ).bind(id, now.slice(0, 10)),
          env.DB.prepare(
            'INSERT INTO provider_runs(id,provider_id,started_at,ended_at,outcome,calls,rows_read,rows_written,error_code) VALUES(?,?,?,?,?,?,?,?,?)',
          ).bind(
            crypto.randomUUID(),
            id,
            now,
            new Date().toISOString(),
            'failure',
            1,
            0,
            result.meta.rows_written,
            errorCode,
          ),
        ]);
    }
    if (Date.now() - started > 10_000) break;
  }
  if (fixture || changed) await publishSnapshot(env, now);
}

export async function publishSnapshot(env: ScheduledEnv, now: string) {
  const owner = crypto.randomUUID();
  const until = new Date(Date.parse(now) + 30_000).toISOString();
  const claimed = await env.DB.prepare(
    `INSERT INTO publisher(key,generation,lease_until,owner,published_at) VALUES('shared',1,?,?,NULL) ON CONFLICT(key) DO UPDATE SET generation=generation+1,lease_until=excluded.lease_until,owner=excluded.owner WHERE (publisher.lease_until IS NULL OR publisher.lease_until<=?) AND (publisher.published_at IS NULL OR publisher.published_at<=?)`,
  )
    .bind(until, owner, now, new Date(Date.parse(now) - 60000).toISOString())
    .run();
  if (!claimed.meta.changes) return 0;
  const metrics = await env.DB.prepare(
    'SELECT id,json FROM latest_metrics ORDER BY id LIMIT 100',
  ).all<{ id: string; json: string }>();
  const publisher = await env.DB.prepare(
    'SELECT generation FROM publisher WHERE key=? AND owner=?',
  )
    .bind('shared', owner)
    .first<{ generation: number }>();
  if (!publisher) return 0;
  const snapshot = {
    revision: publisher.generation,
    generatedAt: now,
    metrics: metrics.results.map((row) => JSON.parse(row.json)),
    partial: metrics.results.length >= 100,
  };
  await persistAlerts(
    env.DB,
    snapshot.metrics,
    now,
    owner,
    publisher.generation,
  );
  await env.SNAPSHOTS.put('snapshot:v1:shared', JSON.stringify(snapshot));
  await env.DB.prepare(
    'UPDATE publisher SET lease_until=NULL,owner=NULL,published_at=? WHERE key=? AND owner=? AND generation=?',
  )
    .bind(now, 'shared', owner, publisher.generation)
    .run();
  return publisher.generation;
}
