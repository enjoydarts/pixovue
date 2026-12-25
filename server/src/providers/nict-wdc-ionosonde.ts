/**
 * NICT WDC ionosonde fixture normalizer.
 *
 * The public catalog identifies four domestic stations and 15-minute
 * automatically scaled text data, but its current file links and wire format
 * are not exposed by the catalog page. This module therefore accepts only
 * explicitly synthetic records. It has no network or raw-file parser.
 */

export const NICT_WDC_STATIONS = ['WK546', 'TO536', 'YG431', 'OK426'] as const;
export type NictWdcStation = typeof NICT_WDC_STATIONS[number];
export type NictWdcQuality = 'valid' | 'missing';

export interface NictWdcIonosondeObservation {
  station: NictWdcStation;
  at: number;
  parameter: 'foF2';
  value: number | null;
  unit: 'MHz';
  quality: NictWdcQuality;
}

export interface NictWdcIonosondeFixture {
  synthetic: true;
  observations: NictWdcIonosondeObservation[];
}

const MAX_ROWS = 4096;
const MAX_BODY = 1_000_000;
const STATIONS = new Set<string>(NICT_WDC_STATIONS);
const own = (value: unknown): value is Record<string, unknown> =>
  !!value && typeof value === 'object' && !Array.isArray(value);

/** Parse an explicit JST ISO timestamp. Offset-less local time is rejected. */
function jstTimestamp(value: unknown): number | null {
  if (typeof value !== 'string' || value.length > 40) return null;
  const text = value.trim();
  const match = /^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2})(?::(\d{2}))?(?:\.(\d{1,3}))?\+09:00$/.exec(text);
  if (!match) return null;
  const [, year, month, day, hour, minute, second = '0', fraction = '0'] = match;
  const epoch = Date.parse(text);
  if (!Number.isFinite(epoch)) return null;
  // Date.parse normalizes impossible calendar dates; verify the wall clock in JST.
  const jst = new Date(epoch + 9 * 3600_000);
  if (jst.getUTCFullYear() !== Number(year) || jst.getUTCMonth() + 1 !== Number(month)
    || jst.getUTCDate() !== Number(day) || jst.getUTCHours() !== Number(hour)
    || jst.getUTCMinutes() !== Number(minute) || jst.getUTCSeconds() !== Number(second)
    || jst.getUTCMilliseconds() !== Number(fraction.padEnd(3, '0'))) return null;
  return Math.floor(epoch / 1000);
}

/**
 * Normalize synthetic observations only. Unknown stations, parameters,
 * qualities, timestamps, or values invalidate the entire fixture.
 */
export function normalizeNictWdcIonosondeFixture(input: unknown, now: number): NictWdcIonosondeFixture | null {
  if (!Number.isFinite(now) || !own(input) || input.synthetic !== true
    || !Array.isArray(input.observations) || input.observations.length > MAX_ROWS) return null;

  const observations: NictWdcIonosondeObservation[] = [];
  for (const row of input.observations) {
    if (!own(row)) return null;
    const at = jstTimestamp(row.observedAtJst);
    if (at === null || at < now - 30 * 86400 || at > now + 60) return null;
    if (typeof row.station !== 'string' || !STATIONS.has(row.station)) return null;
    if (row.parameter !== 'foF2' || row.unit !== 'MHz') return null;
    if (row.quality === 'missing') {
      if (row.value !== null) return null;
      observations.push({ station: row.station as NictWdcStation, at, parameter: 'foF2', value: null, unit: 'MHz', quality: 'missing' });
      continue;
    }
    if (row.quality !== 'valid' || typeof row.value !== 'number' || !Number.isFinite(row.value)
      || row.value <= 0 || row.value > 100) return null;
    observations.push({ station: row.station as NictWdcStation, at, parameter: 'foF2', value: row.value, unit: 'MHz', quality: 'valid' });
  }

  observations.sort((a, b) => a.station.localeCompare(b.station) || a.at - b.at);
  const deduped = new Map<string, NictWdcIonosondeObservation>();
  for (const row of observations) deduped.set(`${row.station}:${row.at}:${row.parameter}`, row);
  return { synthetic: true, observations: [...deduped.values()] };
}

/** WDC automation is inactive until official file format and unattended access are verified. */
export function nictWdcIonosondeEnabled(): false { return false; }

/** UTF-8/JSON parser intentionally accepts only a small, explicitly synthetic envelope. */
export function parseNictWdcIonosondeFixture(text: string, now: number): NictWdcIonosondeFixture | null {
  if (typeof text !== 'string' || text.length > MAX_BODY) return null;
  try {
    return normalizeNictWdcIonosondeFixture(JSON.parse(text), now);
  } catch {
    return null;
  }
}

/** Deterministic synthetic sample for integration tests; never a live-data fallback. */
export function nictWdcFixture(nowEpochSeconds: number): NictWdcIonosondeFixture | null {
  if (!Number.isSafeInteger(nowEpochSeconds)) return null;
  const jst = (epoch: number): string => new Date((epoch + 9 * 3600) * 1000).toISOString().replace('Z', '+09:00');
  const at = nowEpochSeconds - (nowEpochSeconds % 900);
  return normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [
    { station: 'WK546', observedAtJst: jst(at), parameter: 'foF2', value: 7.2, unit: 'MHz', quality: 'valid' },
    { station: 'TO536', observedAtJst: jst(at), parameter: 'foF2', value: 8.1, unit: 'MHz', quality: 'valid' },
    { station: 'YG431', observedAtJst: jst(at), parameter: 'foF2', value: 9.4, unit: 'MHz', quality: 'valid' },
    { station: 'OK426', observedAtJst: jst(at), parameter: 'foF2', value: null, unit: 'MHz', quality: 'missing' },
  ] }, nowEpochSeconds);
}
