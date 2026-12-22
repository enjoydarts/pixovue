import { applyRootCandidate, countryCandidate, type Aggregate } from '../../server/src/internet-health/aggregate.ts';
import { baselineForWindow, buildBaseline } from '../../server/src/internet-health/baseline.ts';
import { advanceState, initialState } from '../../server/src/internet-health/state.ts';
import { REGISTRY } from '../../server/src/internet-health/registry.ts';
import type { RegionHealth, RootTuple } from '../../server/src/internet-health/contract.ts';
import type { CollectorStorage } from './storage.ts';

const ROOT_IDS: Record<4 | 6, number[]> = { 4: [1009, 1004, 1001], 6: [2009, 2004, 2001] };
const isoSeconds = (value: number): string => new Date(value * 1000).toISOString().replace('.000Z', 'Z');

function combinedVersion(roots: readonly Aggregate[]): string {
  let hash = 0x811c9dc5;
  for (const char of [...roots].map((root) => `${root.msm}:${root.cohortVersion}`).sort().join('|')) {
    hash ^= char.charCodeAt(0);
    hash = Math.imul(hash, 0x01000193) >>> 0;
  }
  return `collector-${hash.toString(16).padStart(8, '0')}`;
}

export interface RegionRecord {
  country: string;
  af: 4 | 6;
  windowEnd: number;
  fetchedAt: number;
  asOf: number | null;
  cohortVersion: string;
  region: RegionHealth;
}

export function evaluateWindow(aggregates: readonly Aggregate[], now: number, storage: CollectorStorage): RegionRecord[] {
  const groups = new Map<string, Aggregate[]>();
  for (const aggregate of aggregates) {
    const key = `${aggregate.country}:${aggregate.af}:${aggregate.windowEnd}`;
    const list = groups.get(key) ?? [];
    list.push(aggregate);
    groups.set(key, list);
  }
  const records: RegionRecord[] = [];
  for (const roots of groups.values()) {
    const first = roots[0]!;
    // Keep unmeasured countries implicit; this avoids repeatedly publishing 498 empty rows.
    if (!roots.some((root) => root.reporting > 0)) continue;
    const rootOrder = ROOT_IDS[first.af];
    roots.sort((a, b) => rootOrder.indexOf(a.msm) - rootOrder.indexOf(b.msm));
    const validRoots = roots.length === 3 && roots.every((root, index) => root.msm === rootOrder[index]
      && root.country === first.country && root.af === first.af && root.windowEnd === first.windowEnd);
    const cohort = combinedVersion(roots);
    const evaluated: Aggregate[] = [];
    const baselineReady: boolean[] = [];
    for (const root of roots) {
      const samples = storage.baselineSamples(root.country, root.af, root.msm, root.cohortVersion, now);
      const baseline = baselineForWindow(buildBaseline(samples, now), root);
      const ready = !!baseline?.ready;
      baselineReady.push(ready);
      evaluated.push(ready ? applyRootCandidate(root, { p50: baseline.p50, mad: baseline.mad ?? 0,
        lossPct: baseline.lossPct, ready: true }) : { ...root, candidate: 'none', candidates: [],
        candidateAsns: { rtt: [], loss: [] } });
    }
    for (const aggregate of evaluated) storage.saveAggregate(aggregate);
    const fresh = validRoots && evaluated.every((root) => root.quality === 1);
    const stale = now - first.windowEnd > 1800;
    const quality: RegionHealth['q'] = stale ? 3 : fresh ? 1 : 2;
    const ready = validRoots && baselineReady.length === 3 && baselineReady.every(Boolean);
    const reason: RegionHealth['r'] = stale ? 11 : !validRoots ? 4
      : fresh && !ready ? 6 : !fresh ? evaluated.find((root) => root.quality !== 1)?.reason ?? 4 : 0;
    const candidate = quality === 1 && ready ? countryCandidate(evaluated) : 'none';
    const previous = storage.regionState(first.country, first.af, cohort) ?? initialState();
    const advance = ready && (!previous.lastWindow || first.windowEnd - previous.lastWindow === 900);
    const state = advanceState(previous, { windowEnd: first.windowEnd, quality: advance ? quality : 0,
      candidate: advance ? candidate : 'none' });
    const tuples: RootTuple[] = evaluated.map((root) => [root.msm, root.expected, root.reporting, root.asns,
      root.sent, root.received, root.p50, root.p95, stale ? 3 : root.quality, stale ? 11 : root.reason]);
    const region: RegionHealth = { q: quality, s: quality === 1 && ready ? state.state : 0,
      r: reason, b: ready, roots: tuples,
      lastKnownState: state.lastKnownState || null,
      lastKnownAt: state.lastKnownState && state.lastKnownAt !== null ? isoSeconds(state.lastKnownAt) : null };
    storage.saveRegionState(first.country, first.af, cohort, state);
    records.push({ country: first.country, af: first.af, windowEnd: first.windowEnd, fetchedAt: now,
      asOf: evaluated.reduce<number | null>((max, root) => root.maxTimestamp === null ? max : max === null ? root.maxTimestamp : Math.max(max, root.maxTimestamp), null),
      cohortVersion: cohort, region });
  }
  return records;
}

export function measurementIdForCountry(aggregates: readonly Aggregate[], country: string, af: 4 | 6): number[] {
  const ids = new Set(aggregates.filter((item) => item.country === country && item.af === af).map((item) => item.msm));
  return REGISTRY.filter((measurement) => measurement.af === af && ids.has(measurement.id)).map((measurement) => measurement.id);
}
