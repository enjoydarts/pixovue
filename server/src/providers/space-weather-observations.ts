/** Pure normalizers for NOAA GOES/Kp/scales products. No notification policy lives here. */

export type ObservationFamily = 'flare' | 'geomagnetic' | 'radiation' | 'radio';
export type ObservationKind = 'observed' | 'estimated' | 'forecast' | 'published';
export interface Observation {
  at: number;
  family: ObservationFamily;
  kind: ObservationKind;
  level: number;
  value: number;
  unit: string;
}
export type ObservationSource = 'xray' | 'protons' | 'kp' | 'scales';

const MAX_ROWS = 10_000;
const own = (v: unknown): v is Record<string, unknown> => !!v && typeof v === 'object' && !Array.isArray(v);
function numeric(value: unknown, min: number, max: number): number | null {
  let n: number;
  if (typeof value === 'number') n = value;
  else if (typeof value === 'string' && /^\s*[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?\s*$/.test(value)) n = Number(value);
  else return null;
  return Number.isFinite(n) && n >= min && n <= max ? n : null;
}
function timestamp(value: unknown): number | null {
  if (typeof value !== 'string' || value.length > 40) return null;
  const s = value.trim();
  if (!/^\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}:\d{2}(?:\.\d{1,3})?(?:Z|[+-]\d{2}:?\d{2})?$/.test(s)) return null;
  const dateText = /[zZ]|[+-]\d{2}:?\d{2}$/.test(s) ? s : `${s.replace(' ', 'T')}Z`;
  const ms = Date.parse(dateText);
  if (!Number.isFinite(ms)) return null;
  const date = new Date(ms);
  if (!/[zZ]|[+-]\d{2}:?\d{2}$/.test(s)) {
    const m = /^(\d{4})-(\d{2})-(\d{2})/.exec(s)!;
    if (date.getUTCFullYear() !== Number(m[1]) || date.getUTCMonth() + 1 !== Number(m[2]) || date.getUTCDate() !== Number(m[3])) return null;
  }
  return Math.floor(ms / 1000);
}
function rows(input: unknown, requiredHeaders: string[]): Record<string, unknown>[] | null {
  if (!Array.isArray(input) || input.length > MAX_ROWS) return null;
  if (input.length === 0) return [];
  const first = input[0];
  if (Array.isArray(first)) {
    if (!first.every(item => typeof item === 'string')) return null;
    const headers = first as string[];
    if (!requiredHeaders.every(header => headers.includes(header))) return null;
    const out: Record<string, unknown>[] = [];
    for (const row of input.slice(1)) {
      if (!Array.isArray(row) || row.length !== headers.length) continue;
      out.push(Object.fromEntries(headers.map((key, i) => [key, row[i]])));
    }
    return out;
  }
  if (input.every(own) && requiredHeaders.every(header => header in first)
    && input.every(row => requiredHeaders.every(header => header in row))) return input as Record<string, unknown>[];
  return null;
}
function xrayLevel(flux: number): number {
  if (flux >= 2e-3) return 5;
  if (flux >= 1e-3) return 4;
  if (flux >= 1e-4) return 3;
  if (flux >= 5e-5) return 2;
  if (flux >= 1e-5) return 1;
  return 0;
}
function protonLevel(pfu: number): number {
  if (pfu >= 100_000) return 5;
  if (pfu >= 10_000) return 4;
  if (pfu >= 1_000) return 3;
  if (pfu >= 100) return 2;
  if (pfu >= 10) return 1;
  return 0;
}
function kpLevel(kp: number): number {
  if (kp >= 9) return 5;
  if (kp >= 8) return 4;
  if (kp >= 7) return 3;
  if (kp >= 6) return 2;
  if (kp >= 5) return 1;
  return 0;
}
function energyKey(value: unknown): string { return typeof value === 'string' ? value.toLowerCase().replace(/[\s_]/g, '') : ''; }
function recent(at: number, now: number, maxAge: number, maxFuture: number): boolean {
  return at >= now - maxAge && at <= now + maxFuture;
}
function boundedObservations(source: ObservationSource, input: unknown, now: number): Observation[] | null {
  const header = source === 'xray' || source === 'protons' ? ['time_tag', 'energy', 'flux'] : ['time_tag'];
  const normalized = rows(input, header);
  if (!normalized) return null;
  const deduped = new Map<string, Observation>();
  for (const row of normalized) {
    const at = timestamp(row.time_tag);
    if (at === null || at > now + 48 * 3600) continue;
    let observation: Observation | null = null;
    if (source === 'xray') {
      if (!energyKey(row.energy).startsWith('0.1-0.8')) continue;
      const flux = numeric(row.flux, 0, 1);
      if (flux === null || !recent(at, now, 7 * 3600, 0)) continue;
      observation = { at, family: 'flare', kind: 'observed', level: xrayLevel(flux), value: flux, unit: 'W/m²' };
    } else if (source === 'protons') {
      const energy = energyKey(row.energy);
      if (energy !== '>=10mev' && energy !== '>=10.0mev') continue;
      const flux = numeric(row.flux, 0, 1e9);
      if (flux === null || !recent(at, now, 25 * 3600, 0)) continue;
      observation = { at, family: 'radiation', kind: 'observed', level: protonLevel(flux), value: flux, unit: 'pfu' };
    } else if (source === 'kp') {
      const value = numeric(row.kp ?? row.Kp, 0, 9);
      const observed = typeof row.observed === 'string' ? row.observed.trim().toLowerCase() : '';
      // The dedicated Kp history endpoint has a `Kp` field and is observed by contract;
      // the forecast endpoint uses lowercase `kp` and a mandatory explicit classification.
      const kind: ObservationKind | null = observed === 'observed' ? 'observed' : observed === 'estimated' ? 'estimated' : observed === 'predicted' || observed === 'forecast' ? 'forecast' : !observed && typeof row.Kp !== 'undefined' ? 'observed' : null;
      if (value === null || !kind) return null;
      if (kind !== 'forecast' && at > now + 60) continue;
      if (!recent(at, now, 48 * 3600, 48 * 3600)) continue;
      observation = { at, family: 'geomagnetic', kind, level: kpLevel(value), value, unit: 'Kp' };
    }
    if (observation) deduped.set(`${observation.at}:${observation.family}:${observation.kind}`, observation);
  }
  return [...deduped.values()].sort((a, b) => a.at - b.at || a.family.localeCompare(b.family));
}

type ScaleItem = { Scale?: unknown; Text?: unknown; MinorProb?: unknown; MajorProb?: unknown; Prob?: unknown };
function scaleLevel(value: unknown): number | null {
  if (typeof value === 'number') return Number.isInteger(value) && value >= 0 && value <= 5 ? value : null;
  if (typeof value === 'string' && /^[0-5]$/.test(value.trim())) return Number(value.trim());
  return null;
}
function scaleTimestamp(date: unknown, time: unknown): number | null {
  if (typeof date !== 'string' || typeof time !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(date) || !/^\d{2}:\d{2}:\d{2}$/.test(time)) return null;
  return timestamp(`${date}T${time}Z`);
}
function normalizeScales(input: unknown, now: number): Observation[] | null {
  if (!own(input) || !Object.keys(input).some(key => key === '0' || key === '1' || key === '2' || key === '3')) return null;
  const result: Observation[] = [];
  const day0 = input['0'];
  if (day0 !== undefined) {
    if (!own(day0)) return null;
    const at = scaleTimestamp(day0.DateStamp, day0.TimeStamp);
    if (at === null || at > now + 15 * 60) return null;
    for (const [key, family] of [['R', 'radio'], ['S', 'radiation'], ['G', 'geomagnetic']] as const) {
      const value = day0[key];
      if (value === null || value === undefined) continue;
      if (!own(value)) return null;
      const level = scaleLevel((value as ScaleItem).Scale);
      if (level === null) continue;
      result.push({ at, family, kind: 'published', level, value: level, unit: 'scale' });
    }
  }
  for (const key of ['1', '2', '3']) {
    const day = input[key];
    if (day === undefined) continue;
    if (!own(day)) return null;
    const at = scaleTimestamp(day.DateStamp, day.TimeStamp);
    // NOAA's day-1 forecast can be stamped at the current-day publication time,
    // which is already a few minutes old by the time the response is read.
    const allowedAge = key === '1' ? 24 * 3600 : 60;
    if (at === null || at < now - allowedAge || at > now + 4 * 86400) return null;
    const g = day.G;
    if (g !== undefined && g !== null) {
      if (!own(g)) return null;
      const level = scaleLevel((g as ScaleItem).Scale);
      if (level !== null) result.push({ at, family: 'geomagnetic', kind: 'forecast', level, value: level, unit: 'scale' });
    }
    for (const [family, field, level, itemKey] of [
      ['radio', 'R', 1, 'MinorProb'], ['radio', 'R', 3, 'MajorProb'], ['radiation', 'S', 0, 'Prob'],
    ] as const) {
      const item = day[field];
      if (item === undefined || item === null) continue;
      if (!own(item)) return null;
      const probability = numeric(item[itemKey], 0, 100);
      if (probability !== null) result.push({ at, family, kind: 'forecast', level, value: probability, unit: '%' });
    }
  }
  return result.sort((a, b) => a.at - b.at || a.family.localeCompare(b.family) || a.level - b.level);
}

/** `scales` is NOAA-published daily context, not an instantaneous detector input. */
export function normalizeObservations(source: ObservationSource, input: unknown, now: number): Observation[] | null {
  if (!Number.isFinite(now)) return null;
  return source === 'scales' ? normalizeScales(input, now) : boundedObservations(source, input, now);
}
