import type { Aggregate } from './aggregate.ts';

export interface BaselineSample {
  country: string;
  af: 4 | 6;
  msm: number;
  cohortVersion: string;
  windowEnd: number;
  p50: number | null;
  lossPct: number | null;
  quality: number;
  candidate?: string;
  anomaly?: boolean;
}

export interface Baseline {
  country: string;
  af: 4 | 6;
  msm: number;
  cohortVersion: string;
  slot: number;
  computedAt: number;
  nWindows: number;
  nDays: number;
  p50: number | null;
  mad: number | null;
  lossPct: number | null;
  ready: boolean;
}

const median = (values: number[]): number | null => {
  if (!values.length) return null;
  const sorted = [...values].sort((a, b) => a - b);
  const mid = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[mid]! : (sorted[mid - 1]! + sorted[mid]!) / 2;
};

/** Builds one four-hour UTC slot from matching, eligible, non-anomalous history. */
export function buildBaseline(samples: readonly BaselineSample[], now: number): Baseline[] {
  const eligible = samples.filter((sample) => sample.quality === 1 && !sample.anomaly
    && sample.candidate !== 'rtt' && sample.candidate !== 'loss'
    && Number.isSafeInteger(sample.windowEnd) && sample.windowEnd < now - 24 * 3600
    && sample.windowEnd >= now - 28 * 86400);
  const keys = new Map<string, BaselineSample[]>();
  for (const sample of eligible) {
    const slot = Math.floor(((sample.windowEnd % 86400) + 86400) % 86400 / 14400);
    const key = [sample.country, sample.af, sample.msm, sample.cohortVersion, slot].join(':');
    const list = keys.get(key) ?? [];
    list.push(sample);
    keys.set(key, list);
  }
  const result: Baseline[] = [];
  for (const list of keys.values()) {
    const first = list[0]!;
    const slot = Math.floor(((first.windowEnd % 86400) + 86400) % 86400 / 14400);
    const days = new Set(list.map((sample) => Math.floor(sample.windowEnd / 86400))).size;
    const rtts = list.flatMap((sample) => sample.p50 === null ? [] : [sample.p50]);
    const losses = list.flatMap((sample) => sample.lossPct === null ? [] : [sample.lossPct]);
    const p50 = median(rtts);
    const mad = p50 === null ? null : median(rtts.map((value) => Math.abs(value - p50)));
    const ready = list.length >= 56 && days >= 7 && p50 !== null && losses.length >= 56;
    result.push({ country: first.country, af: first.af, msm: first.msm,
      cohortVersion: first.cohortVersion, slot, computedAt: now, nWindows: list.length, nDays: days,
      p50, mad, lossPct: median(losses), ready });
  }
  return result.sort((a, b) => a.country.localeCompare(b.country) || a.af - b.af || a.msm - b.msm || a.slot - b.slot);
}

export function baselineForWindow(baselines: readonly Baseline[], aggregate: Aggregate): Baseline | undefined {
  const slot = Math.floor(((aggregate.windowEnd % 86400) + 86400) % 86400 / 14400);
  return baselines.find((baseline) => baseline.country === aggregate.country && baseline.af === aggregate.af
    && baseline.msm === aggregate.msm && baseline.cohortVersion === aggregate.cohortVersion && baseline.slot === slot);
}
