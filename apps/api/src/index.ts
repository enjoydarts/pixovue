import { Hono } from 'hono';
import { bodyLimit } from 'hono/body-limit';
import { runScheduled } from './scheduler/index.js';
import type {
  D1Database,
  KVNamespace,
  ScheduledController,
  ExecutionContext,
} from '@cloudflare/workers-types';
import { FeedSchema, serializeFeed, ConfigSchema } from '@pixovue/contracts';
import { clockOffsets, formatPages } from '@pixovue/domain';
import fixtureConfig from '../../../examples/config.fixture.json';
import {
  isOpenMeteo,
  isLocationProvider,
  providerAvailable,
  providerLimits,
  resolveWeatherLocation,
  type ProviderEnv,
} from './providers/policy.js';

export interface Env extends ProviderEnv {
  DB: D1Database;
  SNAPSHOTS: KVNamespace;
  ACCESS_ISSUER?: string;
  ACCESS_AUDIENCE?: string;
  ACCESS_JWKS_URL?: string;
  ADMIN_EMAILS?: string;
}

type DeviceIdentity = { id: string; revision: number };
const app = new Hono<{
  Bindings: Env;
  Variables: { device: DeviceIdentity };
}>();
app.use('/internal/*', bodyLimit({ maxSize: 32768 }));
app.use('/v1/device/acks', bodyLimit({ maxSize: 1024 }));
app.use('/v1/device/*', async (c, next) => {
  c.header('Cache-Control', 'private, no-store');
  const device = await authenticate(c.req.header('Authorization'), c.env.DB);
  if (!device)
    return c.json(
      {
        error: {
          code: 'unauthorized',
          message: 'Invalid device token',
          requestId: crypto.randomUUID(),
        },
      },
      401,
    );
  const minute = Math.floor(Date.now() / 60000);
  const rate = await c.env.DB.prepare(
    'INSERT INTO device_rate(device_id,minute_utc,requests) VALUES(?,?,1) ON CONFLICT(device_id) DO UPDATE SET minute_utc=excluded.minute_utc,requests=CASE WHEN device_rate.minute_utc=excluded.minute_utc THEN device_rate.requests+1 ELSE 1 END WHERE device_rate.minute_utc<>excluded.minute_utc OR device_rate.requests<6',
  )
    .bind(device.id, minute)
    .run();
  if (rate.meta.changes !== 1)
    return c.json(
      {
        error: {
          code: 'rate_limit',
          message: 'Too many requests',
          requestId: crypto.randomUUID(),
        },
      },
      429,
      { 'Retry-After': String(60 - (Math.floor(Date.now() / 1000) % 60)) },
    );
  c.set('device', device);
  await next();
});
app.use('/internal/*', async (c, next) => {
  const host = new URL(c.req.url).hostname;
  const local = ['127.0.0.1', 'localhost', '[::1]'].includes(host);
  if (c.env.FIXTURE_MODE === 'true' ? !local : host !== 'api.pixovue.internal')
    return c.json({ error: 'not_found' }, 404);
  c.header('Cache-Control', 'private, no-store');
  if (!(await authorizeAdmin(c.req.header('Authorization'), c.env)))
    return c.json({ error: 'unauthorized' }, 401);
  await next();
});

app.get('/healthz', (c) => c.json({ status: 'ok' }));

app.get('/v1/device/info', async (c) => {
  const device = c.get('device');
  return c.json(
    {
      deviceId: device.id,
      contractVersion: 1,
      revision: device.revision,
      serverTime: new Date().toISOString(),
    },
    200,
    { 'Cache-Control': 'private, no-store' },
  );
});

app.get('/v1/device/feed', async (c) => {
  const device = c.get('device');
  const requestedMode = c.req.query('mode');
  const mode = requestedMode ?? 'standard';
  if (
    !['standard', 'market', 'environment', 'developer', 'night'].includes(mode)
  )
    return c.json(
      {
        error: {
          code: 'bad_request',
          message: 'Invalid mode',
          requestId: crypto.randomUUID(),
        },
      },
      400,
    );
  const fixture = c.env.FIXTURE_MODE === 'true';
  let snapshot = (
    fixture
      ? await c.env.SNAPSHOTS.get('snapshot:v1:shared', 'json').catch(
          () => null,
        )
      : null
  ) as Record<string, unknown> | null;
  if (!snapshot) {
    const [rows, revision] = await Promise.all([
      c.env.DB.prepare(
        fixture
          ? 'SELECT json AS value FROM latest_metrics ORDER BY id LIMIT 100'
          : 'SELECT m.json AS value,m.provider_id AS providerId FROM latest_metrics m JOIN providers p ON p.id=m.provider_id WHERE p.enabled=1 ORDER BY m.id LIMIT 100',
      ).all(),
      c.env.DB.prepare(
        "SELECT generation FROM publisher WHERE key='shared'",
      ).first<{ generation: number }>(),
    ]);
    snapshot = {
      metrics: rows.results
        .filter(
          (row) => fixture || providerAvailable(c.env, String(row.providerId)),
        )
        .map((row) => JSON.parse(String(row.value))),
      revision: revision?.generation ?? 0,
    };
  }
  const now = new Date().toISOString();
  const savedConfig = await c.env.DB.prepare(
    'SELECT json,revision FROM app_config WHERE key=?',
  )
    .bind('main')
    .first<{ json: string; revision: number }>();
  const configResult = savedConfig
    ? ConfigSchema.safeParse(JSON.parse(savedConfig.json))
    : ConfigSchema.safeParse({
        ...fixtureConfig,
        revision: 0,
        fixtureMode: c.env.FIXTURE_MODE === 'true',
      });
  if (!configResult.success)
    return c.json(
      {
        error: {
          code: 'configuration_invalid',
          message: 'Fixture configuration is invalid',
          requestId: crypto.randomUUID(),
        },
      },
      503,
    );
  const config = configResult.data;
  if (config.fixtureMode !== (c.env.FIXTURE_MODE === 'true'))
    return c.json(
      {
        error: {
          code: 'configuration_invalid',
          message: 'Environment configuration mismatch',
          requestId: crypto.randomUUID(),
        },
      },
      503,
    );
  const alerts = await c.env.DB.prepare(
    'SELECT a.id,a.severity,json_extract(a.body_json, "$.label") AS label,json_extract(a.body_json, "$.value") AS value,a.created_at AS createdAt,a.expires_at AS expiresAt FROM alert_events a LEFT JOIN device_alerts d ON d.alert_id=a.id AND d.device_id=? WHERE a.expires_at>? AND d.acked_at IS NULL ORDER BY CASE a.severity WHEN "critical" THEN 0 WHEN "warn" THEN 1 ELSE 2 END,a.created_at DESC LIMIT 5',
  )
    .bind(device.id, now)
    .all();
  const payload: Record<string, unknown> =
    snapshot && typeof snapshot === 'object' ? snapshot : {};
  const metrics = Array.isArray(payload.metrics) ? payload.metrics : [];
  const resolvedLocation = await resolveWeatherLocation(
    c.env.DB,
    config,
    c.env,
    new Date(now),
  );
  const locationKey = resolvedLocation.key;
  const availableMetrics = fixture
    ? metrics
    : metrics
        .filter((metric) => {
          if (
            !metric ||
            typeof metric !== 'object' ||
            typeof metric.id !== 'string'
          )
            return false;
          if (!metric.id.startsWith('weather.')) return true;
          return !!locationKey && metric.extra?.locationKey === locationKey;
        })
        .map((metric) =>
          resolvedLocation.quality === 'stale' &&
          metric.id.startsWith('weather.') &&
          metric.quality !== 'unavailable'
            ? { ...metric, quality: 'stale' }
            : metric,
        );
  const selectedMode = requestedMode ?? config.defaultMode;
  const desired = config.modes[selectedMode as keyof typeof config.modes] ?? [];
  let feed = FeedSchema.parse({
    schemaVersion: 1,
    deviceId: device.id,
    revision: Number(payload.revision ?? 0),
    configRevision: config.revision,
    mode: selectedMode,
    serverTime: now,
    pollAfterSec: config.pollSec,
    partial: payload.partial === true,
    locationQuality: resolvedLocation.quality,
    clockOffsets: clockOffsets(new Date(now)),
    pages: formatPages(
      availableMetrics as Parameters<typeof formatPages>[0],
      desired.slice(0, 16),
      config.display.durationSec,
      new Date(now),
      config,
    ),
    alerts: alerts.results ?? [],
  });
  let response: string;
  while (true) {
    try {
      response = serializeFeed(feed);
      break;
    } catch {
      if (feed.pages.length === 0)
        return c.json(
          {
            error: {
              code: 'unavailable',
              message: 'Feed exceeds size limit',
              requestId: crypto.randomUUID(),
            },
          },
          503,
        );
      feed = { ...feed, pages: feed.pages.slice(0, -1), partial: true };
    }
  }
  await c.env.DB.prepare(
    'UPDATE devices SET last_seen_at=? WHERE id=? AND (last_seen_at IS NULL OR last_seen_at<?)',
  )
    .bind(now, device.id, new Date(Date.parse(now) - 300000).toISOString())
    .run();
  return c.body(response, 200, {
    'Content-Type': 'application/json; charset=utf-8',
    'Cache-Control': 'private, no-store',
  });
});

app.post('/v1/device/acks', async (c) => {
  const device = c.get('device');
  const body = await c.req.json<{ ids?: unknown }>().catch(() => null);
  if (
    !body ||
    !Array.isArray(body.ids) ||
    body.ids.length > 5 ||
    body.ids.some(
      (id) => typeof id !== 'string' || id.length < 1 || id.length > 64,
    )
  )
    return c.json(
      {
        error: {
          code: 'bad_request',
          message: 'Expected up to five alert IDs',
          requestId: crypto.randomUUID(),
        },
      },
      400,
    );
  const now = new Date().toISOString();
  for (const id of body.ids as string[]) {
    await c.env.DB.prepare(
      'INSERT INTO device_alerts(device_id, alert_id, expires_at, acked_at) SELECT ?, id, expires_at, ? FROM alert_events WHERE id = ? ON CONFLICT(device_id, alert_id) DO UPDATE SET acked_at = excluded.acked_at',
    )
      .bind(device.id, now, id)
      .run();
  }
  return c.body(null, 204);
});

app.get('/internal/v1/config', async (c) => {
  if (!(await authorizeAdmin(c.req.header('Authorization'), c.env)))
    return c.json({ error: 'unauthorized' }, 401);
  const config = await c.env.DB.prepare(
    'SELECT json, revision, updated_at FROM app_config WHERE key = ?',
  )
    .bind('main')
    .first<{ json: string; revision: number; updated_at: string }>();
  const parsed = ConfigSchema.safeParse(
    config
      ? JSON.parse(config.json)
      : {
          ...fixtureConfig,
          revision: 0,
          fixtureMode: c.env.FIXTURE_MODE === 'true',
        },
  );
  if (!parsed.success) return c.json({ error: 'invalid_config' }, 503);
  return c.json({
    ...parsed.data,
    ...(config ? { updatedAt: config.updated_at } : {}),
  });
});

app.put('/internal/v1/config', async (c) => {
  if (!(await authorizeAdmin(c.req.header('Authorization'), c.env)))
    return c.json({ error: 'unauthorized' }, 401);
  const body = await c.req
    .json<{ expectedRevision?: number; config?: unknown }>()
    .catch(() => null);
  if (
    !body ||
    !Number.isInteger(body.expectedRevision) ||
    body.expectedRevision === undefined ||
    !body.config ||
    typeof body.config !== 'object'
  )
    return c.json({ error: 'bad_request' }, 400);
  const current = await c.env.DB.prepare(
    'SELECT json,revision FROM app_config WHERE key = ?',
  )
    .bind('main')
    .first<{ json: string; revision: number }>();
  if ((current?.revision ?? 0) !== body.expectedRevision)
    return c.json({ error: 'revision_conflict' }, 409);
  const revision = body.expectedRevision + 1;
  const validated = ConfigSchema.safeParse({ ...body.config, revision });
  if (!validated.success)
    return c.json(
      { error: 'invalid_config', issues: validated.error.issues },
      400,
    );
  if (validated.data.fixtureMode !== (c.env.FIXTURE_MODE === 'true'))
    return c.json({ error: 'fixture_mode_mismatch' }, 400);
  const configJson = JSON.stringify(validated.data);
  const write = c.env.DB.prepare(
    'INSERT INTO app_config(key,json,revision,updated_at) VALUES(?,?,?,?) ON CONFLICT(key) DO UPDATE SET json=excluded.json,revision=excluded.revision,updated_at=excluded.updated_at WHERE app_config.revision=?',
  ).bind(
    'main',
    configJson,
    revision,
    new Date().toISOString(),
    body.expectedRevision,
  );
  const priorConfig = current
    ? ConfigSchema.safeParse(JSON.parse(current.json))
    : null;
  const prior = priorConfig?.success
    ? priorConfig.data
    : ConfigSchema.parse({
        ...fixtureConfig,
        revision: 0,
        fixtureMode: c.env.FIXTURE_MODE === 'true',
      });
  const locationChanged =
    c.env.FIXTURE_MODE !== 'true' &&
    JSON.stringify(validated.data.location) !== JSON.stringify(prior.location);
  const guard =
    "EXISTS(SELECT 1 FROM app_config WHERE key='main' AND revision=? AND json=?)";
  const result = locationChanged
    ? (
        await c.env.DB.batch([
          write,
          c.env.DB.prepare(
            "DELETE FROM latest_metrics WHERE provider_id IN ('open-meteo-weather','open-meteo-aqi','jma-warning') AND " +
              guard,
          ).bind(revision, configJson),
          c.env.DB.prepare(
            "UPDATE alert_events SET expires_at=? WHERE metric_id='WEATHER' AND expires_at>? AND " +
              guard,
          ).bind(
            new Date().toISOString(),
            new Date().toISOString(),
            revision,
            configJson,
          ),
          c.env.DB.prepare(
            "UPDATE providers SET lease_owner=NULL,lease_until=NULL,next_due_at=NULL WHERE id IN ('open-meteo-weather','open-meteo-aqi','jma-warning') AND " +
              guard,
          ).bind(revision, configJson),
        ])
      )[0]
    : await write.run();
  if (result.meta.changes !== 1)
    return c.json({ error: 'revision_conflict' }, 409);
  return c.json({ revision });
});

app.get('/internal/v1/devices', async (c) =>
  c.json(
    (
      await c.env.DB.prepare(
        'SELECT id,name,enabled,revision,last_seen_at AS lastSeenAt,config_json AS config FROM devices ORDER BY id LIMIT 50',
      ).all()
    ).results,
  ),
);
app.post('/internal/v1/devices', async (c) => {
  const body = await c.req.json<{ name?: unknown }>().catch(() => null);
  const name = body?.name;
  if (typeof name !== 'string' || !name.trim() || name.trim().length > 48)
    return c.json({ error: 'invalid_name' }, 400);
  const id = crypto.randomUUID(),
    token = btoa(
      String.fromCharCode(...crypto.getRandomValues(new Uint8Array(32))),
    )
      .replace(/\+/g, '-')
      .replace(/\//g, '_')
      .replace(/=+$/, '');
  const hash = await tokenHash(token);
  const inserted = await c.env.DB.prepare(
    'INSERT INTO devices(id,token_hash,name) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM devices WHERE enabled=1)<5',
  )
    .bind(id, hash, name.trim())
    .run();
  if (inserted.meta.changes !== 1)
    return c.json({ error: 'device_limit' }, 400);
  return c.json({ id, name: name.trim(), token }, 201);
});
app.patch('/internal/v1/devices/:id', async (c) => {
  const body = await c.req.json<{ name?: string; enabled?: boolean }>();
  const result = await c.env.DB.prepare(
    'UPDATE devices SET name=COALESCE(?,name),enabled=COALESCE(?,enabled),revision=revision+1 WHERE id=?',
  )
    .bind(
      body.name ?? null,
      body.enabled === undefined ? null : Number(body.enabled),
      c.req.param('id'),
    )
    .run();
  return result.meta.changes
    ? c.json({ ok: true })
    : c.json({ error: 'not_found' }, 404);
});
app.post('/internal/v1/devices/:id/rotate-token', async (c) => {
  const token = btoa(
    String.fromCharCode(...crypto.getRandomValues(new Uint8Array(32))),
  )
    .replace(/\+/g, '-')
    .replace(/\//g, '_')
    .replace(/=+$/, '');
  const result = await c.env.DB.prepare(
    'UPDATE devices SET token_hash=?,revision=revision+1 WHERE id=?',
  )
    .bind(await tokenHash(token), c.req.param('id'))
    .run();
  return result.meta.changes
    ? c.json({ token })
    : c.json({ error: 'not_found' }, 404);
});
app.post('/internal/v1/devices/:id/revoke', async (c) =>
  c.json({
    revoked:
      (
        await c.env.DB.prepare(
          'UPDATE devices SET enabled=0,revision=revision+1 WHERE id=?',
        )
          .bind(c.req.param('id'))
          .run()
      ).meta.changes > 0,
  }),
);
app.get('/internal/v1/providers', async (c) =>
  c.json(
    (
      await c.env.DB.prepare(
        "SELECT p.id,p.enabled,p.interval_sec AS intervalSec,p.daily_quota AS dailyQuota,p.next_due_at AS nextDueAt,p.fail_count AS failCount,u.calls AS callsToday,u.units AS unitsToday FROM providers p LEFT JOIN provider_usage_daily u ON u.provider_id=p.id AND u.day_utc=date('now') ORDER BY p.id LIMIT 50",
      ).all()
    ).results
      .map((row) => ({
        ...row,
        verified: providerAvailable(c.env, String(row.id)),
        minIntervalSec: providerLimits(String(row.id)).intervalSec,
        maxDailyQuota: providerLimits(String(row.id)).dailyQuota,
      }))
      .sort((left, right) => Number(right.verified) - Number(left.verified)),
  ),
);
app.get('/internal/v1/location', async (c) => {
  const saved = await c.env.DB.prepare(
    "SELECT json FROM app_config WHERE key='main'",
  ).first<{ json: string }>();
  const config = ConfigSchema.safeParse(
    saved
      ? JSON.parse(saved.json)
      : {
          ...fixtureConfig,
          revision: 0,
          fixtureMode: c.env.FIXTURE_MODE === 'true',
        },
  );
  if (!config.success) return c.json({ error: 'invalid_config' }, 503);
  const resolved = await resolveWeatherLocation(
    c.env.DB,
    config.data,
    c.env,
    new Date(),
  );
  return c.json({
    quality: resolved.quality,
    label: resolved.label ?? null,
    observedAt: resolved.observedAt ?? null,
  });
});
app.post('/internal/v1/providers/:id/test', async (c) => {
  const id = c.req.param('id');
  const fixture = c.env.FIXTURE_MODE === 'true';
  const saved = fixture
    ? null
    : await c.env.DB.prepare(
        "SELECT json FROM app_config WHERE key='main'",
      ).first<{ json: string }>();
  const config = ConfigSchema.safeParse(
    saved
      ? JSON.parse(saved.json)
      : { ...fixtureConfig, revision: 0, fixtureMode: fixture },
  );
  const location = config.success
    ? await resolveWeatherLocation(c.env.DB, config.data, c.env, new Date())
    : null;
  return c.json({
    providerId: id,
    ok:
      providerAvailable(c.env, id) &&
      (!isLocationProvider(id) || !!location?.key),
    fixture,
    dryRun: true,
  });
});
app.patch('/internal/v1/providers/:id', async (c) => {
  const id = c.req.param('id');
  if (!providerAvailable(c.env, id))
    return c.json({ error: 'provider_changes_disabled' }, 403);
  const limits = providerLimits(id);
  const body = await c.req
    .json<{
      enabled?: boolean;
      intervalSec?: number;
      dailyQuota?: number;
      termsAccepted?: boolean;
    }>()
    .catch(() => null);
  if (
    !body ||
    (body.enabled !== undefined && typeof body.enabled !== 'boolean') ||
    (body.intervalSec !== undefined &&
      (!Number.isInteger(body.intervalSec) ||
        body.intervalSec < limits.intervalSec)) ||
    (body.dailyQuota !== undefined &&
      (!Number.isInteger(body.dailyQuota) ||
        body.dailyQuota < 1 ||
        body.dailyQuota > limits.dailyQuota))
  )
    return c.json({ error: 'invalid_provider_config' }, 400);
  if (isLocationProvider(id) && body.enabled === true) {
    if (isOpenMeteo(id) && body.termsAccepted !== true)
      return c.json({ error: 'terms_confirmation_required' }, 400);
    const saved = await c.env.DB.prepare(
      "SELECT json FROM app_config WHERE key='main'",
    ).first<{ json: string }>();
    const config = ConfigSchema.safeParse(
      saved
        ? JSON.parse(saved.json)
        : { ...fixtureConfig, revision: 0, fixtureMode: false },
    );
    if (
      !config.success ||
      !(await resolveWeatherLocation(c.env.DB, config.data, c.env, new Date()))
        .key
    )
      return c.json({ error: 'location_required' }, 400);
  }
  const write = c.env.DB.prepare(
    'UPDATE providers SET enabled=COALESCE(?,enabled),interval_sec=COALESCE(?,interval_sec),daily_quota=COALESCE(?,daily_quota),revision=revision+1 WHERE id=?',
  ).bind(
    body.enabled === undefined ? null : Number(body.enabled),
    body.intervalSec ?? null,
    body.dailyQuota ?? null,
    id,
  );
  const result =
    body.enabled === false
      ? (
          await c.env.DB.batch([
            write,
            c.env.DB.prepare(
              'UPDATE providers SET lease_owner=NULL,lease_until=NULL,next_due_at=NULL WHERE id=? AND enabled=0',
            ).bind(id),
            c.env.DB.prepare(
              'DELETE FROM latest_metrics WHERE provider_id=? AND EXISTS(SELECT 1 FROM providers WHERE id=? AND enabled=0)',
            ).bind(id, id),
          ])
        )[0]
      : await write.run();
  return result.meta.changes
    ? c.json({ ok: true })
    : c.json({ error: 'not_found' }, 404);
});
app.post('/internal/v1/providers/:id/refresh', async (c) => {
  const id = c.req.param('id');
  const fixture = c.env.FIXTURE_MODE === 'true';
  if (!providerAvailable(c.env, id))
    return c.json({ error: 'provider_not_verified' }, 503);
  const request = await c.req.json<{ dryRun?: boolean }>().catch(() => null);
  const row = await c.env.DB.prepare('SELECT enabled FROM providers WHERE id=?')
    .bind(id)
    .first<{ enabled: number }>();
  if (!row) return c.json({ error: 'not_found' }, 404);
  if (request?.dryRun !== false)
    return c.json({
      providerId: id,
      fixture,
      dryRun: true,
      ok: !!row.enabled,
    });
  if (!row.enabled) return c.json({ error: 'provider_disabled' }, 409);
  if (fixture)
    await c.env.DB.prepare(
      'UPDATE providers SET next_due_at=? WHERE id=? AND enabled=1',
    )
      .bind(new Date().toISOString(), id)
      .run();
  await runScheduled(c.env, Date.now());
  return c.json({ providerId: id, queued: true, fixture });
});
app.get('/internal/v1/metrics', async (c) =>
  c.json(
    (
      await c.env.DB.prepare(
        'SELECT id,json,fetched_at AS fetchedAt FROM latest_metrics ORDER BY id LIMIT 100',
      ).all()
    ).results,
  ),
);
app.get('/internal/v1/runs', async (c) => {
  const requestedLimit = Number(c.req.query('limit') ?? 50);
  const limit = Number.isInteger(requestedLimit)
    ? Math.min(50, Math.max(1, requestedLimit))
    : 50;
  return c.json(
    (
      await c.env.DB.prepare(
        'SELECT id,provider_id AS providerId,started_at AS startedAt,ended_at AS endedAt,outcome,calls,rows_read AS rowsRead,rows_written AS rowsWritten,error_code AS errorCode FROM provider_runs ORDER BY started_at DESC,id DESC LIMIT ?',
      )
        .bind(limit)
        .all()
    ).results,
  );
});
app.get('/internal/v1/alerts', async (c) =>
  c.json(
    (
      await c.env.DB.prepare(
        'SELECT id,metric_id AS metricId,severity,body_json AS body,created_at AS createdAt,expires_at AS expiresAt FROM alert_events ORDER BY created_at DESC LIMIT 50',
      ).all()
    ).results,
  ),
);
app.get('/internal/v1/rules', async (c) =>
  c.json(
    (
      await c.env.DB.prepare(
        'SELECT id,metric_id AS metricId,config_json AS config,enabled,revision FROM event_rules ORDER BY id LIMIT 100',
      ).all()
    ).results,
  ),
);
app.put('/internal/v1/rules', async (c) => {
  const body = await c.req
    .json<{
      rules?: Array<{
        id: string;
        metricId: string;
        config: unknown;
        enabled: boolean;
        revision: number;
      }>;
    }>()
    .catch(() => null);
  if (!body || !Array.isArray(body.rules) || body.rules.length > 100)
    return c.json({ error: 'bad_request' }, 400);
  const statements = body.rules.map((rule) =>
    c.env.DB.prepare(
      'INSERT INTO event_rules(id,metric_id,config_json,enabled,revision) VALUES(?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET metric_id=excluded.metric_id,config_json=excluded.config_json,enabled=excluded.enabled,revision=excluded.revision WHERE event_rules.revision=?',
    ).bind(
      rule.id,
      rule.metricId,
      JSON.stringify(rule.config),
      Number(rule.enabled),
      rule.revision,
      rule.revision - 1,
    ),
  );
  await c.env.DB.batch(statements);
  return c.json({
    ok: true,
    revision: Math.max(0, ...body.rules.map((r) => r.revision)),
  });
});
app.post('/internal/v1/alerts/test', async (c) => {
  const id = crypto.randomUUID(),
    now = new Date().toISOString(),
    expiry = new Date(Date.now() + 300000).toISOString();
  await c.env.DB.prepare(
    'INSERT INTO alert_events(id,dedupe_key,metric_id,severity,body_json,created_at,expires_at) VALUES(?,?,?,?,?,?,?)',
  )
    .bind(
      id,
      `test:${id}`,
      'test',
      'info',
      JSON.stringify({ label: 'TEST', value: 'PIXOVUE' }),
      now,
      expiry,
    )
    .run();
  return c.json({ id });
});
app.post('/internal/v1/simulator', async (c) => {
  const body = await c.req.json().catch(() => ({}));
  return c.json({ fixture: true, feed: body });
});

async function tokenHash(token: string) {
  const digest = await crypto.subtle.digest(
    'SHA-256',
    new TextEncoder().encode(token),
  );
  return [...new Uint8Array(digest)]
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
}

async function authenticate(header: string | undefined, db: D1Database) {
  if (!header?.startsWith('Bearer ')) return null;
  const token = header.slice(7);
  if (!/^[A-Za-z0-9_-]{43,64}$/.test(token)) return null;
  const hash = await crypto.subtle.digest(
    'SHA-256',
    new TextEncoder().encode(token),
  );
  const tokenHash = [...new Uint8Array(hash)]
    .map((byte) => byte.toString(16).padStart(2, '0'))
    .join('');
  return db
    .prepare(
      'SELECT id, revision FROM devices WHERE token_hash = ? AND enabled = 1',
    )
    .bind(tokenHash)
    .first<{ id: string; revision: number }>();
}

async function authorizeAdmin(header: string | undefined, env: Env) {
  if (env.FIXTURE_MODE === 'true') return header === 'Bearer local-admin';
  if (
    !header?.startsWith('Bearer ') ||
    !env.ACCESS_JWKS_URL ||
    !env.ACCESS_ISSUER ||
    !env.ACCESS_AUDIENCE
  )
    return false;
  try {
    const [encodedHeader, encodedPayload, signature] = header
      .slice(7)
      .split('.');
    const payload = JSON.parse(
      atob(encodedPayload.replace(/-/g, '+').replace(/_/g, '/')),
    );
    const jwtHeader = JSON.parse(
      atob(encodedHeader.replace(/-/g, '+').replace(/_/g, '/')),
    );
    const audience = Array.isArray(payload.aud) ? payload.aud : [payload.aud];
    const allowed = (env.ADMIN_EMAILS ?? '')
      .split(',')
      .map((email) => email.trim().toLowerCase())
      .filter(Boolean);
    if (
      jwtHeader.alg !== 'RS256' ||
      payload.iss !== env.ACCESS_ISSUER ||
      !audience.includes(env.ACCESS_AUDIENCE) ||
      !Number.isFinite(payload.exp) ||
      payload.exp * 1000 <= Date.now() ||
      (payload.nbf !== undefined &&
        (!Number.isFinite(payload.nbf) || payload.nbf * 1000 > Date.now())) ||
      !allowed.includes(String(payload.email ?? '').toLowerCase())
    )
      return false;
    const jwksUrl = new URL(env.ACCESS_JWKS_URL);
    if (
      jwksUrl.protocol !== 'https:' ||
      jwksUrl.origin !== new URL(env.ACCESS_ISSUER).origin
    )
      return false;
    const response = await fetch(jwksUrl, {
      redirect: 'manual',
      signal: AbortSignal.timeout(5000),
    });
    if (!response.ok) return false;
    const { keys } = (await response.json()) as {
      keys: Array<JsonWebKey & { kid?: string }>;
    };
    const jwk = keys.find((key) => key.kid === jwtHeader.kid);
    if (!jwk) return false;
    const key = await crypto.subtle.importKey(
      'jwk',
      jwk,
      { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' },
      false,
      ['verify'],
    );
    const bytes = (value: string) =>
      Uint8Array.from(atob(value.replace(/-/g, '+').replace(/_/g, '/')), (c) =>
        c.charCodeAt(0),
      );
    return crypto.subtle.verify(
      'RSASSA-PKCS1-v1_5',
      key,
      bytes(signature),
      new TextEncoder().encode(`${encodedHeader}.${encodedPayload}`),
    );
  } catch {
    return false;
  }
}

app.notFound((c) =>
  c.req.path.startsWith('/internal/')
    ? c.json({ error: 'not_found' }, 404)
    : c.json(
        {
          error: {
            code: 'not_found',
            message: 'Not found',
            requestId: crypto.randomUUID(),
          },
        },
        404,
      ),
);

app.onError((error, c) => {
  console.error(
    JSON.stringify({
      event: 'request_error',
      requestId: crypto.randomUUID(),
      name: error.name,
    }),
  );
  return c.json(
    {
      error: {
        code: 'internal',
        message: 'Request failed',
        requestId: crypto.randomUUID(),
      },
    },
    500,
  );
});

export default {
  fetch: app.fetch,
  async scheduled(event: ScheduledController, env: Env, ctx: ExecutionContext) {
    ctx.waitUntil(runScheduled(env, event.scheduledTime));
  },
};
