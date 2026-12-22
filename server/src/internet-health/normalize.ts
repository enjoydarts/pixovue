import { matchesMeasurementTargetAddress, matchesMeasurementTargetName, REGISTRY, type AddressFamily } from './registry.ts';

export interface NormalizeExpected {
  measurementId: number;
  af: AddressFamily;
  target: string;
  windowStart: number;
  windowEnd: number;
  now?: number;
  expectedProbeIds: ReadonlySet<number>;
}

export interface NormalizedSample {
  probeId: number;
  timestamp: number;
  measurementId: number;
  af: AddressFamily;
  fw: number;
  sent: number;
  received: number;
  rtts: number[];
  timeouts: number;
  errors: number;
  kind: 'ok' | 'error';
}

export interface NormalizeResult {
  samples: NormalizedSample[];
  invalid: number;
  conflicts: number;
  unsupported: number;
  futureTimestamp: boolean;
}

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === 'object' && value !== null && !Array.isArray(value);
const integer = (value: unknown): value is number => Number.isSafeInteger(value);
const finite = (value: unknown): value is number => typeof value === 'number' && Number.isFinite(value);

type LatestRow = { row: Record<string, unknown>; keyedProbeId?: number };
function rowsFromLatest(raw: unknown): LatestRow[] | null {
  if (Array.isArray(raw)) return raw.every(isRecord) ? raw.map((row) => ({ row })) : null;
  if (!isRecord(raw)) return null;
  const rows: LatestRow[] = [];
  for (const [key, value] of Object.entries(raw)) {
    const keyedProbeId = Number(key);
    if (!integer(keyedProbeId)) return null;
    if (Array.isArray(value)) {
      if (!value.every(isRecord)) return null;
      for (const row of value) {
        if (row.prb_id !== undefined && row.prb_id !== keyedProbeId) return null;
        rows.push({ row: row.prb_id === undefined ? { ...row, prb_id: keyedProbeId } : row, keyedProbeId });
      }
    } else if (isRecord(value)) {
      if (value.prb_id !== undefined && value.prb_id !== keyedProbeId) return null;
      rows.push({ row: value.prb_id === undefined ? { ...value, prb_id: keyedProbeId } : value, keyedProbeId });
    } else return null;
  }
  return rows;
}

type Parsed = { sample: NormalizedSample; fingerprint: string };

function parseRow(row: Record<string, unknown>, expected: NormalizeExpected): Parsed | 'skip' | 'invalid' | 'unsupported' {
  const probeId = row.prb_id;
  const timestamp = row.timestamp;
  if (!integer(probeId) || row.msm_id !== expected.measurementId || row.af !== expected.af
      || !integer(timestamp)) return 'invalid';
  if (!expected.expectedProbeIds.has(probeId)) return 'skip';
  if (expected.now !== undefined && timestamp > expected.now) return 'invalid';
  // latest commonly contains versions outside the selected 15-minute window; those are not bad schema.
  if (timestamp < expected.windowStart || timestamp >= expected.windowEnd) return 'skip';
  const fw = row.fw;
  if (!integer(fw) || (row.type !== undefined && row.type !== 'ping')) return 'unsupported';
  // RIPE documents fw 4750–4999 as the 4750 result format and fw >=5000 as
  // the 5000 format. Keep the supported range bounded and require its major mver.
  const legacyFormat = fw >= 4750 && fw <= 4999 && row.mver === undefined;
  const currentFormat = fw >= 5000 && fw <= 5999 && validMver(row.mver) && row.mver.startsWith('2.');
  if (!legacyFormat && !currentFormat) return 'unsupported';
  if (!integer(row.dup) || row.dup < 0 || row.dup > 100) return 'invalid';
  // Only zero-duplicate rows have been observed. Positive duplicate rows remain fail-closed
  // until a real public sample confirms how top-level counts map to per-packet markers.
  if (row.dup !== 0) return 'unsupported';
  const measurement = REGISTRY.find((entry) => entry.id === expected.measurementId);
  if (!measurement || measurement.af !== expected.af) return 'invalid';
  const rowError = row.error !== undefined;
  if (measurement.target !== expected.target) return 'invalid';
  const hasDstName = row.dst_name !== undefined && row.dst_name !== null;
  const hasDstAddress = row.dst_addr !== undefined && row.dst_addr !== null;
  if ((!rowError && !hasDstName && !hasDstAddress)
      || (hasDstName && !matchesMeasurementTargetName(row.dst_name, measurement))
      || (hasDstAddress && !matchesMeasurementTargetAddress(row.dst_addr, measurement))) return 'invalid';

  const result = row.result;
  if ((!Array.isArray(result) && !rowError) || (Array.isArray(result) && result.length > 100)) return 'invalid';
  const sent = row.sent;
  const received = row.rcvd;
  if (!rowError && (!integer(sent) || !integer(received) || sent < 1 || sent > 100 || received < 0 || received > sent)) return 'invalid';
  const safeSent = rowError ? 0 : sent as number;
  const safeReceived = rowError ? 0 : received as number;

  const rtts: number[] = [];
  let timeouts = 0;
  let errors = 0;
  for (const packet of Array.isArray(result) ? result : []) {
    if (!isRecord(packet)) return 'invalid';
    if (packet.dup !== undefined && (!integer(packet.dup) || packet.dup < 0 || packet.dup > 1)) return 'invalid';
    if (packet.dup === 1) return 'unsupported';
    if (packet.x === '*') { timeouts++; continue; }
    if (packet.error !== undefined || (packet.x !== undefined && typeof packet.x === 'string')) { errors++; continue; }
    if (!finite(packet.rtt) || packet.rtt <= 0 || packet.rtt > 60_000) return 'invalid';
    rtts.push(packet.rtt);
  }
  if (!rowError && errors === 0 && (timeouts > safeSent || rtts.length + timeouts !== safeSent)) return 'invalid';
  if (!rowError && rtts.length !== safeReceived) return 'invalid';
  const sample: NormalizedSample = {
    probeId, timestamp, measurementId: expected.measurementId, af: expected.af, fw,
    sent: safeSent, received: safeReceived, rtts, timeouts, errors: errors + Number(rowError),
    kind: rowError || errors > 0 ? 'error' : 'ok',
  };
  return { sample, fingerprint: JSON.stringify([sample.sent, sample.received, sample.rtts, sample.timeouts, sample.errors, sample.kind]) };
}

function validMver(value: unknown): value is string {
  return typeof value === 'string' && /^\d+\.\d+\.\d+$/.test(value);
}

/** Parses RIPE Atlas latest responses without retaining raw payloads or addresses. */
export function normalizeLatest(raw: unknown, expected: NormalizeExpected): NormalizeResult {
  const rows = rowsFromLatest(raw);
  if (!rows) return { samples: [], invalid: 1, conflicts: 0, unsupported: 0, futureTimestamp: false };
  const byKey = new Map<string, Parsed | 'conflict'>();
  let invalid = 0;
  let conflicts = 0;
  let unsupported = 0;
  let futureTimestamp = false;
  const put = (parsed: Parsed) => {
    const key = `${parsed.sample.measurementId}:${parsed.sample.probeId}:${parsed.sample.timestamp}`;
    const previous = byKey.get(key);
    if (previous === undefined) byKey.set(key, parsed);
    else if (previous === 'conflict' || previous.fingerprint !== parsed.fingerprint) {
      const original = previous === 'conflict' ? undefined : previous.sample;
      byKey.set(key, { sample: original ? { ...original, kind: 'error', rtts: [], received: 0, errors: 1 }
        : parsed.sample, fingerprint: 'conflict' });
      conflicts++;
    }
  };
  const sentinel = (row: Record<string, unknown>): Parsed | null => {
    const probeId = row.prb_id;
    const timestamp = row.timestamp;
    if (!integer(probeId) || !expected.expectedProbeIds.has(probeId) || !integer(timestamp)
        || timestamp < expected.windowStart || timestamp >= expected.windowEnd
        || row.msm_id !== expected.measurementId || row.af !== expected.af) {
      // Future observations are retained as an error sentinel to hide an older good sample.
      if (integer(probeId) && expected.expectedProbeIds.has(probeId) && integer(timestamp)
          && expected.now !== undefined && timestamp > expected.now
          && row.msm_id === expected.measurementId && row.af === expected.af) {
        return { sample: { probeId, timestamp, measurementId: expected.measurementId, af: expected.af,
          fw: integer(row.fw) ? row.fw : 0, sent: 0, received: 0, rtts: [], timeouts: 0, errors: 1, kind: 'error' },
        fingerprint: `future:${timestamp}` };
      }
      return null;
    }
    return { sample: { probeId, timestamp, measurementId: expected.measurementId, af: expected.af,
      fw: integer(row.fw) ? row.fw : 0, sent: 0, received: 0, rtts: [], timeouts: 0, errors: 1, kind: 'error' },
    fingerprint: `invalid:${String(row.fw)}:${String(row.type)}` };
  };
  for (const item of rows) {
    const row = item.row;
    if (integer(row.prb_id) && expected.expectedProbeIds.has(row.prb_id)
        && row.msm_id === expected.measurementId && row.af === expected.af
        && integer(row.timestamp) && expected.now !== undefined && row.timestamp > expected.now) futureTimestamp = true;
    const parsed = parseRow(row, expected);
    if (parsed === 'skip') continue;
    if (parsed === 'invalid') { invalid++; const marker = sentinel(row); if (marker) put(marker); continue; }
    if (parsed === 'unsupported') { unsupported++; const marker = sentinel(row); if (marker) put(marker); continue; }
    put(parsed);
  }
  const samples = [...byKey.values()].filter((value): value is Parsed => value !== 'conflict')
    .map((value) => value.sample)
    .sort((a, b) => a.probeId - b.probeId || a.timestamp - b.timestamp);
  return { samples, invalid, conflicts, unsupported, futureTimestamp };
}
