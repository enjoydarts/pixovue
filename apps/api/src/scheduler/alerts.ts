import type { D1Database } from '@cloudflare/workers-types';
import { ConfigSchema } from '@pixovue/contracts';
import { evaluateAlerts, type AlertState, type Metric } from '@pixovue/domain';
import fixtureConfig from '../../../../examples/config.fixture.json';

export async function persistAlerts(
  db: D1Database,
  metrics: Metric[],
  now: string,
  owner: string,
  generation: number,
) {
  const row = await db
    .prepare('SELECT json FROM app_config WHERE key=?')
    .bind('main')
    .first<{ json: string }>();
  const parsed = ConfigSchema.safeParse(
    row ? JSON.parse(row.json) : fixtureConfig,
  );
  if (!parsed.success || !parsed.data.alerts.enabled) return;
  const stateRow = await db
    .prepare('SELECT json FROM alert_state WHERE key=?')
    .bind('main')
    .first<{ json: string }>();
  const state: AlertState = stateRow ? JSON.parse(stateRow.json) : {};
  const evaluated = evaluateAlerts(metrics, parsed.data, new Date(now), state);
  const guard =
    "EXISTS(SELECT 1 FROM publisher WHERE key='shared' AND owner=? AND generation=? AND lease_until>?)";
  const writes = evaluated.alerts.map((event) =>
    db
      .prepare(
        'INSERT INTO alert_events(id,dedupe_key,metric_id,severity,body_json,created_at,expires_at) SELECT ?,?,?,?,?,?,? WHERE ' +
          guard +
          ' ON CONFLICT(dedupe_key) DO NOTHING',
      )
      .bind(
        event.id,
        event.id,
        event.label,
        event.severity,
        JSON.stringify({ label: event.label, value: event.value }),
        event.createdAt,
        event.expiresAt,
        owner,
        generation,
        now,
      ),
  );
  writes.push(
    db
      .prepare(
        'INSERT INTO alert_state(key,json,updated_at) SELECT ?,?,? WHERE ' +
          guard +
          ' ON CONFLICT(key) DO UPDATE SET json=excluded.json,updated_at=excluded.updated_at',
      )
      .bind(
        'main',
        JSON.stringify(evaluated.state),
        now,
        owner,
        generation,
        now,
      ),
  );
  await db.batch(writes);
}
