import { cohortVersion, selectCohort } from '../../server/src/internet-health/cohort.ts';
import { REGISTRY } from '../../server/src/internet-health/registry.ts';
import { WORLD_COUNTRIES } from '../../server/src/internet-health/world-countries.ts';
import type { CollectorCohort } from '../core.ts';
import type { CollectorStorage } from './storage.ts';

const API = 'https://atlas.ripe.net/api/v2/probes/';
const PAGE_SIZE = 500;
const BATCH_SIZE = 10;
const pause = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

export function activeCohorts(storage: CollectorStorage): CollectorCohort[] {
  const rows = storage.cohorts();
  const result: CollectorCohort[] = [];
  for (const row of rows) for (const measurement of REGISTRY.filter((item) => item.af === row.af)) {
    result.push({ measurementId: measurement.id, country: row.country, af: row.af,
      metadataAt: row.metadataAt, version: cohortVersion(row.probes, measurement.id),
      probes: row.probes.map(({ id, asn }) => ({ id, asn: asn! })) });
  }
  return result;
}

/** Fetches public metadata only; only selected IDs and ASNs are retained. */
export async function refreshCohorts(storage: CollectorStorage, fetcher: typeof fetch = fetch): Promise<number> {
  const metadataAt = Math.floor(Date.now() / 1000);
  for (let offset = 0; offset < WORLD_COUNTRIES.length; offset += BATCH_SIZE) {
    const countries = WORLD_COUNTRIES.slice(offset, offset + BATCH_SIZE);
    const candidates = new Map<string, unknown[]>();
    for (let page = 1; page <= 100; page++) {
      const url = new URL(API);
      url.searchParams.set('country_code__in', countries.join(','));
      url.searchParams.set('page_size', String(PAGE_SIZE));
      url.searchParams.set('page', String(page));
      url.searchParams.set('is_public', 'true');
      url.searchParams.set('status', '1');
      const response = await fetcher(url, { headers: { accept: 'application/json' }, signal: AbortSignal.timeout(20_000) });
      if (!response.ok) { await response.body?.cancel(); throw new Error(`RIPE metadata returned ${response.status}`); }
      const payload: unknown = await response.json();
      if (!payload || typeof payload !== 'object' || !Array.isArray((payload as { results?: unknown }).results)) {
        throw new Error('RIPE metadata response shape invalid');
      }
      const results = (payload as { results: unknown[] }).results;
      for (const country of countries) {
        const rows = candidates.get(country) ?? [];
        rows.push(...results.filter((item) => !!item && typeof item === 'object'
          && (item as { country_code?: unknown }).country_code === country));
        candidates.set(country, rows);
      }
      if (results.length < PAGE_SIZE) break;
      if (page === 100) throw new Error('RIPE metadata page limit reached');
      await pause(250);
    }
    for (const country of countries) {
      const raw = { results: candidates.get(country) ?? [] };
      storage.replaceCohort(country, 4, metadataAt, selectCohort(raw, country, 4, metadataAt));
      storage.replaceCohort(country, 6, metadataAt, selectCohort(raw, country, 6, metadataAt));
    }
    await pause(250);
  }
  storage.markScanCompleted(metadataAt);
  return metadataAt;
}
