/** NICT WDC source parsing and fixture normalization. No network client lives here. */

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

export interface NictWdcArchiveObservation {
  station: NictWdcStation;
  at: number;
  valueMHz: number | null;
}

const MAX_ROWS = 4096;
const MAX_BODY = 1_000_000;
const STATIONS = new Set<string>(NICT_WDC_STATIONS);
const ARCHIVE_MAX_BYTES = 96 * 1024;
const ARCHIVE_MAX_AGE_SECONDS = 48 * 3600;
const ARCHIVE_FOF2_FIELD = 10;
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

/** Automated WDC acquisition remains disabled; archive reads are manual-only. */
export function nictWdcIonosondeEnabled(): false { return false; }

/** Parse an owner-supplied WDC 15-minute text slice; this never fetches data. */
export function parseNictWdcArchiveText(text: unknown, station: NictWdcStation, now: number): NictWdcArchiveObservation[] | null {
  if (typeof text !== 'string' || !text || text.length > ARCHIVE_MAX_BYTES || !Number.isSafeInteger(now)
    || !STATIONS.has(station) || /[^\x00-\x7f]/.test(text)) return null;
  const lines = text.replace(/\r\n?/g, '\n').split('\n');
  const expectedHeader = ['fmin','foE',"h'E",'foEs',"h'Es",'fbEs','foF1',"h'F","h'F2",'foF2','fxF2','M3F2','fxI','hpF2','fxEs','ftEs','fxF1','FSPR','MUF','Es1','Es2','Es','W'];
  let sawHeader = false;
  const byTime = new Map<number, number | null>();
  for (const line of lines) {
    if (!line) continue;
    if (line.startsWith('#')) {
      const header = line.slice(1).split(',').map((column) => column.trim());
      if (header.length !== expectedHeader.length || header.some((column, index) => column !== expectedHeader[index])) return null;
      sawHeader = true;
      continue;
    }
    if (!sawHeader || line.length !== 250) return null;
    const fields = line.split(',');
    if (fields.length !== 24 || fields[0] !== station) return null;
    const timestamp = /^(\d{14}):/.exec(fields[1] ?? '');
    if (!timestamp) return null;
    const parts = timestamp[1]!;
    const year = Number(parts.slice(0, 4)), month = Number(parts.slice(4, 6)), day = Number(parts.slice(6, 8));
    const hour = Number(parts.slice(8, 10)), minute = Number(parts.slice(10, 12)), second = Number(parts.slice(12, 14));
    const wallTime = new Date(Date.UTC(year, month - 1, day, hour, minute, second));
    if (wallTime.getUTCFullYear() !== year || wallTime.getUTCMonth() + 1 !== month || wallTime.getUTCDate() !== day
      || wallTime.getUTCHours() !== hour || wallTime.getUTCMinutes() !== minute || wallTime.getUTCSeconds() !== second
      || minute % 15 !== 0 || second !== 0) return null;
    const at = Math.floor(wallTime.getTime() / 1000) - 9 * 3600;
    if (at < now - ARCHIVE_MAX_AGE_SECONDS) continue;
    if (at > now + 60) return null;
    const field = fields[ARCHIVE_FOF2_FIELD] ?? '';
    const raw = field.slice(0, 5).trim();
    let valueMHz: number | null = null;
    const numeric = /^\s*(\d{1,4})(?:[A-Z])?\s*$/.exec(field.slice(0, 5));
    if (numeric) {
      valueMHz = Number(numeric[1]) / 100;
      if (!Number.isFinite(valueMHz) || valueMHz <= 0 || valueMHz > 100) return null;
    } else if (!/^(?:-{1,5})?$/.test(raw)) return null;
    if (!/^[\sA-Z-]{0,4}$/.test(field.slice(5))) return null;
    if (byTime.has(at) && byTime.get(at) !== valueMHz) return null;
    byTime.set(at, valueMHz);
  }
  if (!sawHeader || !byTime.size) return null;
  return [...byTime].sort(([a], [b]) => a - b).map(([at, valueMHz]) => ({ station, at, valueMHz }));
}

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
