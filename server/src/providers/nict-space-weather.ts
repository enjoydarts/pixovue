/** NICT is intentionally fixture-only until access and derived-data terms are approved. */

export interface NictFixtureObservation {
  at: number;
  family: 'ionosphere';
  kind: 'observed' | 'estimated' | 'forecast';
  level: number;
  value: number;
  unit: 'IP' | 'IN' | 'TEC' | 'ROTI';
  station: string;
}
export interface NictSpaceWeatherFixture {
  synthetic: true;
  observations: NictFixtureObservation[];
}

/** Hard-coded off: there is deliberately no endpoint or fetch implementation in this module. */
export function nictSpaceWeatherEnabled(): false { return false; }

/** Only explicitly synthetic, bounded test fixtures are accepted. */
export function normalizeNictFixture(input: unknown, now: number): NictSpaceWeatherFixture | null {
  if (!Number.isFinite(now) || !input || typeof input !== 'object' || Array.isArray(input)) return null;
  const value = input as Record<string, unknown>;
  if (value.synthetic !== true || !Array.isArray(value.observations) || value.observations.length > 256) return null;
  const observations: NictFixtureObservation[] = [];
  for (const item of value.observations) {
    if (!item || typeof item !== 'object' || Array.isArray(item)) return null;
    const row = item as Record<string, unknown>;
    const at = row.at;
    const level = row.level;
    const measurement = row.value;
    const kind = row.kind;
    const unit = row.unit;
    const station = row.station;
    if (row.family !== 'ionosphere' || typeof at !== 'number' || !Number.isSafeInteger(at) || at < now - 7 * 86400 || at > now + 30 * 86400
      || !Number.isInteger(level) || (level as number) < 0 || (level as number) > 5
      || typeof measurement !== 'number' || !Number.isFinite(measurement) || measurement < 0 || measurement > 1_000_000
      || (kind !== 'observed' && kind !== 'estimated' && kind !== 'forecast')
      || (unit !== 'IP' && unit !== 'IN' && unit !== 'TEC' && unit !== 'ROTI')
      || typeof station !== 'string' || !/^FIXTURE-[A-Z0-9-]{1,24}$/.test(station)) return null;
    observations.push({ at, family: 'ionosphere', kind, level: level as number, value: measurement, unit, station });
  }
  return { synthetic: true, observations: observations.sort((a, b) => a.at - b.at || a.station.localeCompare(b.station)) };
}
