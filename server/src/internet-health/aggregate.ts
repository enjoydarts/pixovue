import type { Probe } from './cohort.ts';
import { normalizeLatest, type NormalizedSample } from './normalize.ts';
import type { Measurement } from './registry.ts';

export type Quality = 0 | 1 | 2 | 3;
export type Reason = 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13;
export interface AsnEvidence {
  asn: number;
  reporting: number;
  sent: number;
  received: number;
  lossPct: number | null;
  p50: number | null;
}
export interface Aggregate {
  country: string;
  af: 4 | 6;
  msm: number;
  cohortVersion: string;
  windowEnd: number;
  expected: number;
  reporting: number;
  asns: number;
  sent: number;
  received: number;
  p50: number | null;
  p95: number | null;
  quality: Quality;
  reason: Reason;
  evidence: AsnEvidence[];
  maxTimestamp: number | null;
  lossPct: number | null;
  complete: boolean;
  candidate: 'none' | 'rtt' | 'loss';
  candidates: ('rtt' | 'loss')[];
  candidateAsns: { rtt: number[]; loss: number[] };
  invalid: number;
  conflicts: number;
  unsupported: number;
  measurementErrors: number;
  futureTimestamp?: boolean;
}

export interface AggregateInput {
  country: string;
  measurement: Measurement;
  probes: readonly Probe[];
  cohortVersion: string;
  latest: unknown;
  windowStart: number;
  windowEnd: number;
  complete: boolean;
  metadataAt: number;
  now: number;
  unavailable?: boolean;
}

export type AggregateNormalizedInput = Omit<AggregateInput, 'latest'> & {
  samples: readonly NormalizedSample[];
  invalid?: number;
  conflicts?: number;
  unsupported?: number;
  futureTimestamp?: boolean;
};

const median = (values: number[]): number | null => {
  if (!values.length) return null;
  const sorted = [...values].sort((a, b) => a - b);
  const mid = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[mid]! : (sorted[mid - 1]! + sorted[mid]!) / 2;
};
const percentile95 = (values: number[]): number | null => {
  if (values.length < 20) return null;
  const sorted = [...values].sort((a, b) => a - b);
  return sorted[Math.ceil(0.95 * sorted.length) - 1] ?? null;
};

function latestByProbe(samples: readonly NormalizedSample[]): Map<number, NormalizedSample> {
  const latest = new Map<number, NormalizedSample>();
  for (const sample of samples) {
    const current = latest.get(sample.probeId);
    if (!current || sample.timestamp > current.timestamp) latest.set(sample.probeId, sample);
  }
  return latest;
}

export function aggregateWindow(input: AggregateInput): Aggregate {
  const normalized = normalizeLatest(input.latest, {
    measurementId: input.measurement.id,
    af: input.measurement.af,
    target: input.measurement.target,
    windowStart: input.windowStart,
    windowEnd: input.windowEnd,
    now: input.now,
    expectedProbeIds: new Set(input.probes.map((probe) => probe.id)),
  });
  return aggregateNormalizedWindow({
    country: input.country, measurement: input.measurement, probes: input.probes,
    cohortVersion: input.cohortVersion, windowStart: input.windowStart, windowEnd: input.windowEnd,
    complete: input.complete, metadataAt: input.metadataAt, now: input.now, unavailable: input.unavailable,
    samples: normalized.samples, invalid: normalized.invalid, conflicts: normalized.conflicts,
    unsupported: normalized.unsupported, futureTimestamp: normalized.futureTimestamp,
  });
}

/** Aggregates already-normalized, ephemeral samples without retaining the raw Atlas rows. */
export function aggregateNormalizedWindow(input: AggregateNormalizedInput): Aggregate {
  const expected = input.probes.length;
  const latest = latestByProbe(input.samples);
  const byAsn = new Map<number, NormalizedSample[]>();
  let sent = 0;
  let received = 0;
  const perProbeRtts: number[] = [];
  let maxTimestamp: number | null = null;
  for (const probe of input.probes) {
    if (probe.asn === null) continue;
    const sample = latest.get(probe.id);
    if (!sample || sample.kind !== 'ok') continue;
    const values = byAsn.get(probe.asn) ?? [];
    values.push(sample);
    byAsn.set(probe.asn, values);
    sent += sample.sent;
    received += sample.received;
    if (sample.received > 0) {
      const p50 = median(sample.rtts);
      if (p50 !== null) perProbeRtts.push(p50);
    }
    maxTimestamp = maxTimestamp === null ? sample.timestamp : Math.max(maxTimestamp, sample.timestamp);
  }
  const evidence: AsnEvidence[] = [...byAsn.entries()].map(([asn, samples]) => {
    const asnSent = samples.reduce((sum, sample) => sum + sample.sent, 0);
    const asnReceived = samples.reduce((sum, sample) => sum + sample.received, 0);
    const rtts = samples.flatMap((sample) => sample.rtts);
    return { asn, reporting: samples.length, sent: asnSent, received: asnReceived,
      lossPct: asnSent ? 100 * (asnSent - asnReceived) / asnSent : null,
      p50: median(rtts) };
  });
  const reported = latest.size;
  const reporting = evidence.reduce((sum, entry) => sum + entry.reporting, 0);
  const measurementErrors = [...latest.values()].filter((sample) => sample.kind === 'error').length;
  const asns = evidence.length;
  const coverage = expected ? reporting / expected : 0;
  const singleAsnDominates = evidence.some((asn) => asn.reporting / Math.max(1, reporting) > 0.5);
  const metadataAge = input.now - input.metadataAt;
  const staleMetadata = !Number.isFinite(metadataAge) || metadataAge >= 48 * 3600;
  const invalidMetadataTime = metadataAge < 0;
  const partialMetadata = metadataAge >= 24 * 3600;
  const unmeasurable = measurementErrors;
  const windowAge = input.now - input.windowEnd;
  const invalidTime = !Number.isFinite(windowAge) || windowAge < 0;
  const staleWindow = windowAge > 30 * 60;
  const invalid = input.invalid ?? 0;
  const conflicts = input.conflicts ?? 0;
  const unsupported = input.unsupported ?? 0;
  const futureTimestamp = input.futureTimestamp ?? false;
  const qualityGate = input.complete && expected >= 10 && reporting >= 10 && asns >= 3
    && coverage >= 0.7 && unmeasurable / expected <= 0.1 && measurementErrors / Math.max(1, expected) <= 0.1
    && !singleAsnDominates && !partialMetadata && !invalidMetadataTime && !invalidTime && !futureTimestamp
    && invalid === 0 && unsupported === 0 && conflicts === 0;
  const quality: Quality = input.unavailable || invalidTime || invalidMetadataTime || staleMetadata || futureTimestamp ? 0
    : staleWindow ? 3 : qualityGate ? 1 : 2;
  const reason: Reason = input.unavailable ? 4
      : invalidTime || invalidMetadataTime || futureTimestamp ? 5
      : staleMetadata ? 7
        : staleWindow ? 11
      : invalid || unsupported ? 5
        : conflicts ? 12
          : !input.complete ? 4
            : !expected || reporting < 10 || coverage < 0.7 ? 1
              : asns < 3 || singleAsnDominates ? 2
                : partialMetadata ? 7 : 0;
  const p50 = median(perProbeRtts);
  const lossPct = sent ? 100 * (sent - received) / sent : null;
  return {
    country: input.country, af: input.measurement.af, msm: input.measurement.id,
    cohortVersion: input.cohortVersion, windowEnd: input.windowEnd, expected, reporting, asns,
    sent, received, p50, p95: percentile95(perProbeRtts), quality, reason, evidence,
    maxTimestamp, lossPct, complete: input.complete, candidate: 'none', candidates: [], candidateAsns: { rtt: [], loss: [] },
    invalid, conflicts, unsupported,
    measurementErrors: Math.max(measurementErrors, Math.max(0, reported - reporting)),
    futureTimestamp,
  };
}

export interface BaselineLike { p50: number | null; mad: number; lossPct: number | null; ready: boolean }
export function applyRootCandidate(aggregate: Aggregate, baseline: BaselineLike): Aggregate {
  if (aggregate.quality !== 1 || !baseline.ready) return aggregate;
  const rttLimit = Math.max((baseline.p50 ?? Infinity) + 20, (baseline.p50 ?? Infinity) * 1.5,
    (baseline.p50 ?? Infinity) + 4 * Math.max(baseline.mad, 5));
  const rttAsns = aggregate.evidence.filter((asn) => asn.p50 !== null && asn.p50 >= rttLimit);
  const candidates: ('rtt' | 'loss')[] = [];
  const candidateAsns: { rtt: number[]; loss: number[] } = { rtt: [], loss: [] };
  if (aggregate.p50 !== null && aggregate.p50 >= rttLimit && rttAsns.length >= 3) {
    candidates.push('rtt'); candidateAsns.rtt = rttAsns.map((entry) => entry.asn);
  }
  const lossAsns = aggregate.evidence.filter((asn) => asn.lossPct !== null && asn.lossPct >= 10);
  if (aggregate.lossPct !== null && baseline.lossPct !== null && aggregate.lossPct >= 10
      && aggregate.lossPct - baseline.lossPct >= 5 && lossAsns.length >= 3) {
    candidates.push('loss'); candidateAsns.loss = lossAsns.map((entry) => entry.asn);
  }
  return { ...aggregate, candidate: candidates[0] ?? 'none', candidates, candidateAsns };
}

/** A national state candidate requires at least two roots with the same evidence kind and 3 shared ASNs. */
export function countryCandidate(roots: readonly Aggregate[]): 'none' | 'rtt' | 'loss' {
  const fresh = roots.filter((root) => root.quality === 1);
  if (fresh.length !== 3) return 'none';
  for (const kind of ['loss', 'rtt'] as const) {
    const matching = fresh.filter((root) => root.candidates.includes(kind));
    if (matching.length < 2) continue;
    for (let left = 0; left < matching.length; left++) for (let right = left + 1; right < matching.length; right++) {
      const rightAsns = new Set(matching[right]!.candidateAsns[kind]);
      const common = matching[left]!.candidateAsns[kind].filter((asn) => rightAsns.has(asn));
      if (new Set(common).size >= 3) return kind;
    }
  }
  return 'none';
}
