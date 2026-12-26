import type { D1Database, Fetcher } from '@cloudflare/workers-types';
import { personalSceneScope, readPersonalScene } from '../personal-scene-cache.ts';
import { isoSeconds, makeEnvelope, requestJson, type Envelope } from '../types.ts';
import type { MyInfraService, MyInfraV2Payload } from './v2-contracts.ts';

export type MyInfraConfig = { id: string; name: string; expectedSeconds: number; ttlSeconds: number };
export type MyInfraEnv = {
  DB?: D1Database;
  PIXOVUE_MY_INFRA_ENABLED?: string;
  PIXOVUE_MY_INFRA_SOURCES?: string;
  PIXOVUE_MY_INFRA_CONSENT_GENERATION?: string;
  MY_INFRA_MONITOR?: Fetcher;
};

const catalog: MyInfraConfig[] = [
  { id: 'sifto', name: 'Sifto処理', expectedSeconds: 900, ttlSeconds: 900 },
  { id: 'geologkit', name: 'GeoLogKit受信', expectedSeconds: 900, ttlSeconds: 900 },
  { id: 'pixovue', name: 'Pixovue上流', expectedSeconds: 1800, ttlSeconds: 900 },
  { id: 'trendivis', name: 'Trendivis同期', expectedSeconds: 900, ttlSeconds: 900 },
  { id: 'linkrovia', name: 'Linkrovia集計', expectedSeconds: 3600, ttlSeconds: 900 },
];

type MonitorReading = {
  service: MyInfraService;
  delayActive: boolean;
  lagSample: 'ok' | 'delayed' | null;
};

function unknown(config: MyInfraConfig, reasonCode: string): MonitorReading {
  return {
    service: { id: config.id, name: config.name, state: 'unknown', checkedAt: null, expiresAt: null, reasonCode, lagSeconds: null },
    delayActive: false, lagSample: null,
  };
}

const epoch = (value: unknown) => typeof value === 'string' ? Date.parse(value) : NaN;

export function normalizeMyInfra(config: MyInfraConfig, raw: unknown, previous: MonitorReading | null, now: Date): MonitorReading {
  if (!raw || typeof raw !== 'object' || Array.isArray(raw)) return unknown(config, 'no_report');
  const value = raw as Record<string, unknown>;
  const checked = epoch(value.checkedAt);
  if (!Number.isFinite(checked) || checked > now.getTime()) return unknown(config, 'invalid_timestamp');
  const suppliedExpiry = value.expiresAt == null ? Infinity : epoch(value.expiresAt);
  const expires = Math.min(checked + config.ttlSeconds * 1000, suppliedExpiry);
  if (!Number.isFinite(expires) || expires <= checked) return unknown(config, 'invalid_timestamp');
  if (expires <= now.getTime()) return unknown(config, 'expired');

  if (previous && epoch(previous.service.checkedAt) >= checked && epoch(previous.service.expiresAt) > now.getTime())
    return previous;
  const service: MyInfraService = {
    id: config.id, name: config.name, state: 'unknown', checkedAt: isoSeconds(new Date(checked)),
    expiresAt: isoSeconds(new Date(expires)), reasonCode: null, lagSeconds: null,
  };
  // An explicit outage is distinct from an inferred processing delay.
  if (value.availability === 'outage' || value.availability === 'degraded') {
    service.state = value.availability;
    service.reasonCode = value.availability === 'outage' ? 'upstream_outage' : 'upstream_degraded';
    return { service, delayActive: false, lagSample: null };
  }
  if (value.scheduled === false) {
    service.state = 'excluded';
    service.reasonCode = 'scheduled_pause';
    return { service, delayActive: false, lagSample: null };
  }
  if (value.availability !== 'ok') return unknown(config, 'no_report');
  const lag = value.lagSeconds;
  if (typeof lag !== 'number' || !Number.isFinite(lag) || lag < 0 || lag > 366 * 86400)
    return unknown(config, 'no_lag');
  service.lagSeconds = lag;
  const lagSample = lag > config.expectedSeconds ? 'delayed' : 'ok';
  const previousFresh = previous && epoch(previous.service.expiresAt) > now.getTime();
  let delayActive = previousFresh ? previous.delayActive : false;
  if (previousFresh && previous.lagSample === lagSample) delayActive = lagSample === 'delayed';
  if (delayActive) {
    service.state = 'degraded';
    service.reasonCode = 'processing_delayed';
  } else if (lagSample === 'delayed') {
    service.reasonCode = 'awaiting_confirmation';
  } else {
    service.state = 'ok';
  }
  return { service, delayActive, lagSample };
}

export async function readMyInfra(env: MyInfraEnv, now: Date): Promise<Envelope<MyInfraV2Payload>> {
  const source = 'pixovue';
  const requested = new Set((env.PIXOVUE_MY_INFRA_SOURCES ?? '').slice(0, 256).split(',').map(value => value.trim()));
  const targets = catalog.filter(config => requested.has(config.id));
  const enabled = env.PIXOVUE_MY_INFRA_ENABLED === 'true';
  const generation = env.PIXOVUE_MY_INFRA_CONSENT_GENERATION;
  const monitor = env.MY_INFRA_MONITOR;
  const db = env.DB;

  const readings = enabled ? await Promise.all(targets.map(async config => {
    if (!monitor || !db || !generation) return unknown(config, 'not_connected');
    const scope = await personalSceneScope(['my-infra-v2', config.id, generation]);
    try {
      const reading = await readPersonalScene<MonitorReading>(db, 'my-infra', scope, source, now, async previous => {
        const raw = await requestJson(`https://my-infra.pixovue.invalid/v1/checks/${config.id}`,
          { method: 'GET', headers: { Accept: 'application/json' } },
          ((input: URL | RequestInfo, init?: RequestInit) => monitor.fetch(String(input), init as Parameters<Fetcher['fetch']>[1])) as unknown as typeof fetch, 4096, 2000);
        const next = normalizeMyInfra(config, raw, previous?.payload ?? null, now);
        const ttl = next.service.expiresAt ? Math.max(0, Math.min(300, Math.floor((epoch(next.service.expiresAt) - now.getTime()) / 1000))) : 60;
        return makeEnvelope(source, next.service.checkedAt ?? isoSeconds(now), now, ttl, next, next.service.state === 'unknown' ? 'partial' : 'ok');
      }, 300);
      return reading.payload ?? unknown(config, 'source_unavailable');
    } catch {
      return unknown(config, 'source_unavailable');
    }
  })) : [];
  const priority = { outage: 0, degraded: 1, unknown: 2, ok: 3, excluded: 4 };
  const services = readings.map(reading => reading.service).sort((a, b) => priority[a.state] - priority[b.state]);
  const total = services.filter(service => service.state !== 'excluded').length;
  const attention = services.filter(service => service.state === 'outage' || service.state === 'degraded').length;
  const missing = services.filter(service => service.state === 'unknown').length;
  const complete = total > 0 && missing === 0;
  // Expiry is checked independently on each row. Keep the envelope valid
  // until the scheduled poll even when an individual monitor times out.
  return makeEnvelope(source, isoSeconds(now), now, 300, {
    version: 2, checkedAt: isoSeconds(now), total, attention, unknown: missing, complete, services,
  }, complete ? 'ok' : 'partial');
}
