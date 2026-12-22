import { aggregateNormalizedWindow, type Aggregate } from '../server/src/internet-health/aggregate.ts';
import type { AddressFamily } from '../server/src/internet-health/registry.ts';
import { REGISTRY } from '../server/src/internet-health/registry.ts';
import { normalizeLatest, type NormalizedSample } from '../server/src/internet-health/normalize.ts';

export interface CollectorProbe { id: number; asn: number }
export interface CollectorCohort {
  measurementId: number;
  country: string;
  af: AddressFamily;
  metadataAt: number;
  version: string;
  probes: readonly CollectorProbe[];
}

interface CohortState extends CollectorCohort {
  key: string;
  measurement: (typeof REGISTRY)[number];
  probeIds: ReadonlySet<number>;
}
interface StoredSample { sample: NormalizedSample; fingerprint: string }
interface WindowBucket {
  samples: Map<string, Map<number, StoredSample>>;
  conflicts: Map<string, number>;
  invalid: Map<string, number>;
  unsupported: Map<string, number>;
  future: Set<string>;
}

const WINDOW_SECONDS = 900;
const integer = (value: unknown): value is number => Number.isSafeInteger(value);
const record = (value: unknown): value is Record<string, unknown> => typeof value === 'object' && value !== null && !Array.isArray(value);

export const STREAM_ACCEPTED_FIELDS = Object.freeze([
  'msm_id', 'prb_id', 'af', 'timestamp', 'type', 'fw', 'mver', 'dst_name', 'dst_addr',
  'dup', 'sent', 'rcvd', 'result', 'error',
] as const);

export function streamSubscriptionFrame(measurementId: number, sendBacklog = false): string {
  if (!REGISTRY.some((measurement) => measurement.id === measurementId)) throw new TypeError('Unsupported measurement');
  const params: Record<string, unknown> = { streamType: 'result', msm: measurementId, acceptedFields: STREAM_ACCEPTED_FIELDS };
  if (sendBacklog) params.sendBacklog = true;
  return JSON.stringify(['atlas_subscribe', params]);
}

/** Returns the acknowledged measurement ID only when the server echoes our exact subscription. */
export function parseSubscriptionAck(frame: unknown): number | null {
  let value = frame;
  if (typeof frame === 'string') {
    try { value = JSON.parse(frame) as unknown; } catch { return null; }
  }
  if (!Array.isArray(value) || value.length !== 2 || value[0] !== 'atlas_subscribed' || !record(value[1])) return null;
  const payload = value[1];
  if (payload.streamType !== 'result' || !integer(payload.msm)
      || !REGISTRY.some((measurement) => measurement.id === payload.msm)
      || !Array.isArray(payload.acceptedFields)
      || payload.acceptedFields.length !== STREAM_ACCEPTED_FIELDS.length
      || !payload.acceptedFields.every((field, index) => field === STREAM_ACCEPTED_FIELDS[index])) return null;
  return payload.msm;
}

/** Pure, bounded in-memory bridge from RIPE stream rows to the existing window aggregate. */
export class CollectorEngine {
  private readonly cohorts: CohortState[];
  private readonly byMeasurement = new Map<number, CohortState[]>();
  private readonly byProbe = new Map<number, Map<number, CohortState>>();
  private readonly windows = new Map<number, WindowBucket>();
  private incomplete = new Set<number>();
  private connectedAt: number | null = null;
  private ready = false;

  constructor(cohorts: readonly CollectorCohort[]) {
    const measurements = new Map(REGISTRY.map((measurement) => [measurement.id, measurement]));
    this.cohorts = cohorts.map((input) => {
      const measurement = measurements.get(input.measurementId);
      if (!measurement || measurement.af !== input.af || !/^[A-Z]{2}$/.test(input.country)
          || !Number.isSafeInteger(input.metadataAt) || !input.version || input.probes.length > 20
          || input.probes.some((probe) => !Number.isSafeInteger(probe.id) || !Number.isSafeInteger(probe.asn) || probe.asn <= 0)) {
        throw new TypeError('Invalid collector cohort');
      }
      const key = `${input.measurementId}:${input.country}:${input.af}:${input.version}`;
      return { ...input, key, measurement, probeIds: new Set(input.probes.map((probe) => probe.id)) };
    });
    for (const cohort of this.cohorts) {
      const list = this.byMeasurement.get(cohort.measurementId) ?? [];
      list.push(cohort);
      this.byMeasurement.set(cohort.measurementId, list);
      const probes = this.byProbe.get(cohort.measurementId) ?? new Map<number, CohortState>();
      for (const probe of cohort.probes) {
        if (probes.has(probe.id)) throw new TypeError('Probe belongs to multiple active cohorts for one measurement');
        probes.set(probe.id, cohort);
      }
      this.byProbe.set(cohort.measurementId, probes);
    }
  }

  /** Call only after all six exact subscription acknowledgements have arrived. */
  markConnected(acknowledgedMeasurements: readonly number[], now: number): boolean {
    const expected = new Set(REGISTRY.map((measurement) => measurement.id));
    const acknowledged = new Set(acknowledgedMeasurements);
    this.ready = Number.isSafeInteger(now) && now >= 0
      && expected.size === acknowledged.size && [...expected].every((id) => acknowledged.has(id));
    this.connectedAt = this.ready ? now : null;
    if (!this.ready) this.markIncomplete(now);
    return this.ready;
  }

  markDisconnected(now: number): void {
    this.ready = false;
    this.connectedAt = null;
    this.markIncomplete(now);
  }

  /** Called for RIPE's upstream warning that stream results were dropped. */
  markUpstreamDrop(now: number): void { this.markIncomplete(now); }

  private markIncomplete(now: number): void {
    if (Number.isSafeInteger(now) && now >= 0) this.incomplete.add((Math.floor(now / WINDOW_SECONDS) + 1) * WINDOW_SECONDS);
  }

  /** Accepts one raw row transiently; no raw values are retained after this call. */
  addResult(raw: unknown, now: number): boolean {
    if (!this.ready || !Number.isSafeInteger(now) || !record(raw)
        || !integer(raw.msm_id) || !integer(raw.prb_id)) return false;
    const measurementId = raw.msm_id;
    const cohorts = this.byMeasurement.get(measurementId);
    const cohort = this.byProbe.get(measurementId)?.get(raw.prb_id);
    if (!cohorts || !cohort) return false;
    const nowWindowEnd = (Math.floor(now / WINDOW_SECONDS) + 1) * WINDOW_SECONDS;
    const timestamp = integer(raw.timestamp) ? raw.timestamp : nowWindowEnd - 1;
    const windowEnd = timestamp > now ? nowWindowEnd : (Math.floor(timestamp / WINDOW_SECONDS) + 1) * WINDOW_SECONDS;
    if (windowEnd < nowWindowEnd - WINDOW_SECONDS || windowEnd > nowWindowEnd) return false;
    const normalized = normalizeLatest([raw], {
      measurementId, af: cohort.af, target: cohort.measurement.target,
      windowStart: windowEnd - WINDOW_SECONDS, windowEnd, now, expectedProbeIds: cohort.probeIds,
    });
    let bucket = this.windows.get(windowEnd);
    if (!bucket) {
      bucket = { samples: new Map(), conflicts: new Map(), invalid: new Map(), unsupported: new Map(), future: new Set() };
      this.windows.set(windowEnd, bucket);
    }
    const increment = (map: Map<string, number>, key: string, amount: number) => map.set(key, (map.get(key) ?? 0) + amount);
    increment(bucket.invalid, cohort.key, normalized.invalid);
    increment(bucket.unsupported, cohort.key, normalized.unsupported);
    if (normalized.futureTimestamp) bucket.future.add(cohort.key);
    for (const sample of normalized.samples) {
      const samples = bucket.samples.get(cohort.key) ?? new Map<number, StoredSample>();
      const previous = samples.get(sample.probeId);
      const fingerprint = JSON.stringify([sample.sent, sample.received, sample.rtts, sample.timeouts, sample.errors, sample.kind]);
      if (!previous || sample.timestamp > previous.sample.timestamp) samples.set(sample.probeId, { sample, fingerprint });
      else if (sample.timestamp === previous.sample.timestamp && previous.fingerprint !== fingerprint) {
        const conflict: NormalizedSample = { ...sample, kind: 'error', received: 0, rtts: [], errors: Math.max(1, sample.errors) };
        samples.set(sample.probeId, { sample: conflict, fingerprint: 'conflict' });
        increment(bucket.conflicts, cohort.key, 1);
      }
      bucket.samples.set(cohort.key, samples);
    }
    while (this.windows.size > 2) {
      const oldest = Math.min(...this.windows.keys());
      this.windows.delete(oldest);
    }
    return normalized.samples.length > 0;
  }

  /** Drains one aligned 15-minute window into aggregates, then discards all sample values. */
  drainWindow(windowEnd: number, now: number): Aggregate[] {
    if (!Number.isSafeInteger(windowEnd) || windowEnd % WINDOW_SECONDS !== 0 || !Number.isSafeInteger(now)) return [];
    const bucket = this.windows.get(windowEnd);
    const complete = this.ready && this.connectedAt !== null && this.connectedAt <= windowEnd - WINDOW_SECONDS
      && !this.incomplete.has(windowEnd);
    const results = this.cohorts.map((cohort) => {
      const samples = [...(bucket?.samples.get(cohort.key)?.values() ?? [])].map((item) => item.sample);
      return aggregateNormalizedWindow({
        country: cohort.country,
        measurement: cohort.measurement,
        probes: cohort.probes.map((probe) => ({ ...probe, country: cohort.country, af: cohort.af, metadataAt: cohort.metadataAt })),
        cohortVersion: cohort.version,
        windowStart: windowEnd - WINDOW_SECONDS,
        windowEnd,
        complete,
        metadataAt: cohort.metadataAt,
        now,
        samples,
        invalid: bucket?.invalid.get(cohort.key) ?? 0,
        conflicts: bucket?.conflicts.get(cohort.key) ?? 0,
        unsupported: bucket?.unsupported.get(cohort.key) ?? 0,
        futureTimestamp: bucket?.future.has(cohort.key) ?? false,
      });
    });
    this.windows.delete(windowEnd);
    this.incomplete.delete(windowEnd);
    return results;
  }
}
