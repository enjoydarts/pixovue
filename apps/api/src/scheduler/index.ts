import type { D1Database, KVNamespace } from '@cloudflare/workers-types';
import { createFixtureMetrics } from '@pixovue/domain';
import { persistAlerts } from './alerts.js';
import { ConfigSchema } from '@pixovue/contracts';
import { fetchOpenMeteo } from '../providers/open-meteo.js';
import { fetchVistinkLocation } from '../providers/vistink.js';
import { fetchCoinGecko } from '../providers/coingecko.js';
import { fetchBitbank } from '../providers/bitbank.js';
import { fetchCloudflareD1 } from '../providers/cloudflare.js';
import { fetchTreasuryYields } from '../providers/treasury.js';
import {
  fetchEodhdMetals,
  fetchEodhdOil,
  fetchEodhdQuotes,
} from '../providers/eodhd.js';
import {
  isOpenMeteo,
  providerAvailable,
  providerLimits,
  productionProviderIds,
  resolveWeatherLocation,
  type ProviderEnv,
} from '../providers/policy.js';
import fixtureConfig from '../../../../examples/config.fixture.json';

export interface ScheduledEnv extends ProviderEnv {
  DB: D1Database;
  SNAPSHOTS: KVNamespace;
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
  units = 1,
) {
  const day = now.slice(0, 10);
  const result = await db
    .prepare(
      'INSERT INTO provider_usage_daily(provider_id,day_utc,calls,units,failures) VALUES(?,?,1,?,0) ON CONFLICT(provider_id,day_utc) DO UPDATE SET calls=calls+1,units=units+excluded.units WHERE calls<?',
    )
    .bind(providerId, day, units, limit)
    .run();
  return result.meta.changes === 1;
}

export async function runScheduled(env: ScheduledEnv, scheduledTime: number) {
  const fixture = env.FIXTURE_MODE === 'true';
  const available = productionProviderIds.filter((id) =>
    providerAvailable(env, id),
  );
  if (!fixture && !available.length) return;
  const now = new Date(scheduledTime).toISOString();
  const filter = fixture
    ? "id LIKE 'fixture.%'"
    : `id IN (${available.map(() => '?').join(',')})`;
  const due = await env.DB.prepare(
    `SELECT id FROM providers WHERE enabled=1 AND (next_due_at IS NULL OR next_due_at<=?) AND ${filter} ORDER BY CASE id WHEN 'vistink-location' THEN 0 ELSE 1 END,next_due_at LIMIT 3`,
  )
    .bind(now, ...(fixture ? [] : available))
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
      : fixture
        ? null
        : ConfigSchema.safeParse({
            ...fixtureConfig,
            revision: 0,
            fixtureMode: false,
          });
    const resolved =
      !fixture && config?.success
        ? await resolveWeatherLocation(env.DB, config.data, env, new Date(now))
        : null;
    const location = resolved?.location ?? null;
    if (!fixture && isOpenMeteo(id) && !location) {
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
    const limits = providerLimits(id);
    const limit = Math.min(
      quota?.daily_quota ?? limits.dailyQuota,
      limits.dailyQuota,
    );
    if (!(await reserveQuota(env.DB, id, now, limit, limits.units))) {
      await env.DB.prepare(
        'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL WHERE id=? AND lease_owner=? AND generation=?',
      )
        .bind(`${now.slice(0, 10)}T23:59:59.999Z`, id, owner, lease.generation)
        .run();
      continue;
    }
    const started = Date.now();
    try {
      if (!fixture && id === 'vistink-location') {
        const locationRecord = await fetchVistinkLocation(env, new Date(now));
        const usesVistink =
          !!config?.success &&
          config.data.location.source === 'vistink' &&
          !config.data.location.override;
        const priorEffectiveLocation = resolved?.location;
        const changedLocation =
          usesVistink &&
          Date.parse(locationRecord.updatedAt ?? '') >=
            scheduledTime - 86400000 &&
          (!priorEffectiveLocation ||
            priorEffectiveLocation.lat !== locationRecord.lat ||
            priorEffectiveLocation.lon !== locationRecord.lon);
        const locationJson = JSON.stringify(locationRecord);
        const finishedAt = new Date().toISOString();
        const statements = [
          env.DB.prepare(
            `INSERT INTO vistink_location(id,json,last_success) SELECT 1,?,? WHERE EXISTS(SELECT 1 FROM providers WHERE id=? AND lease_owner=? AND generation=? AND lease_until>?) ON CONFLICT(id) DO UPDATE SET json=excluded.json,last_success=excluded.last_success WHERE julianday(json_extract(excluded.json,'$.updatedAt'))>julianday(json_extract(vistink_location.json,'$.updatedAt')) OR (julianday(json_extract(excluded.json,'$.updatedAt'))=julianday(json_extract(vistink_location.json,'$.updatedAt')) AND json_extract(excluded.json,'$.lat')=json_extract(vistink_location.json,'$.lat') AND json_extract(excluded.json,'$.lon')=json_extract(vistink_location.json,'$.lon'))`,
          ).bind(
            locationJson,
            finishedAt,
            id,
            owner,
            lease.generation,
            finishedAt,
          ),
        ];
        if (changedLocation) {
          const guard =
            "EXISTS(SELECT 1 FROM vistink_location WHERE id=1 AND json=? AND last_success=?) AND EXISTS(SELECT 1 FROM providers WHERE id=? AND lease_owner=? AND generation=? AND lease_until>?) AND NOT EXISTS(SELECT 1 FROM app_config WHERE key='main' AND (json_extract(json,'$.location.source')='manual' OR json_extract(json,'$.location.override')=1))";
          statements.push(
            env.DB.prepare(
              "UPDATE providers SET next_due_at=NULL,lease_until=NULL,lease_owner=NULL WHERE id IN ('open-meteo-weather','open-meteo-aqi') AND " +
                guard,
            ).bind(
              locationJson,
              finishedAt,
              id,
              owner,
              lease.generation,
              finishedAt,
            ),
          );
          statements.push(
            env.DB.prepare(
              "DELETE FROM latest_metrics WHERE provider_id IN ('open-meteo-weather','open-meteo-aqi') AND " +
                guard,
            ).bind(
              locationJson,
              finishedAt,
              id,
              owner,
              lease.generation,
              finishedAt,
            ),
          );
        }
        statements.push(
          env.DB.prepare(
            'UPDATE providers SET next_due_at=?,lease_until=NULL,lease_owner=NULL,fail_count=0 WHERE id=? AND lease_owner=? AND generation=?',
          ).bind(
            new Date(scheduledTime + lease.intervalSec * 1000).toISOString(),
            id,
            owner,
            lease.generation,
          ),
        );
        const syncResults = await env.DB.batch(statements);
        const result = syncResults[syncResults.length - 1];
        if (result.meta.changes) {
          changed ||= changedLocation && syncResults[0].meta.changes > 0;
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
              0,
              syncResults
                .slice(0, -1)
                .reduce((total, item) => total + item.meta.rows_written, 0),
            )
            .run();
        }
        continue;
      }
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
                extra: { ...metric.extra, locationKey: resolved?.key },
              }),
            )
          : id === 'coingecko'
            ? env.COINGECKO_API_KEY
              ? await fetchCoinGecko(new Date(now), env.COINGECKO_API_KEY)
              : await fetchBitbank(new Date(now))
            : id === 'treasury'
              ? await fetchTreasuryYields(new Date(now))
              : id === 'eodhd-quotes' && env.EODHD_API_TOKEN
                ? await fetchEodhdQuotes(env.EODHD_API_TOKEN, new Date(now))
                : id === 'eodhd-metals' && env.EODHD_API_TOKEN
                  ? await fetchEodhdMetals(env.EODHD_API_TOKEN, new Date(now))
                  : id === 'eodhd-oil' && env.EODHD_API_TOKEN
                    ? await fetchEodhdOil(env.EODHD_API_TOKEN, new Date(now))
                    : id === 'cloudflare-d1' &&
                        env.CLOUDFLARE_READ_TOKEN &&
                        env.CLOUDFLARE_ACCOUNT_ID
                      ? await fetchCloudflareD1(
                          env.CLOUDFLARE_READ_TOKEN,
                          env.CLOUDFLARE_ACCOUNT_ID,
                          new Date(now),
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
      const httpStatus =
        /^(?:CoinGecko|bitbank|Treasury|EODHD|Cloudflare) HTTP (\d{3})$/.exec(
          message,
        )?.[1];
      const errorCode =
        error instanceof Error && error.name === 'ZodError'
          ? 'invalid_response'
          : httpStatus
            ? `upstream_http_${httpStatus}`
            : (error instanceof Error &&
                  ['AbortError', 'TimeoutError'].includes(error.name)) ||
                message === 'Open-Meteo request timed out'
              ? 'timeout'
              : message === 'Open-Meteo request failed'
                ? 'upstream_http_error'
                : error instanceof TypeError ||
                    message === 'Open-Meteo response could not be read'
                  ? /redirect/i.test(message)
                    ? 'transport_redirect'
                    : /network|connection|socket/i.test(message)
                      ? 'transport_network'
                      : /abortsignal|timeout/i.test(message)
                        ? 'transport_signal'
                        : /illegal invocation|receiver|this/i.test(message)
                          ? 'transport_invocation'
                          : /url|protocol|scheme/i.test(message)
                            ? 'transport_url'
                            : 'transport_error'
                  : message === 'Treasury yield data unavailable'
                    ? 'no_publication'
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
