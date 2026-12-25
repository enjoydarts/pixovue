/**
 * NICT Himawari/SEDA integration gate.
 *
 * The official ASCII file linked by the live public tree and its current schema
 * have not been validated in this environment. This module therefore accepts
 * only an explicitly marked Pixovue synthetic fixture. It has no network client
 * and must not be used to parse or ingest official files yet.
 */

export type NictSedaAutomationStatus = 'not_confirmed';
export type NictSedaFixtureSensor = 'electron' | 'proton';

export interface NictSedaFixtureObservation {
  observedAt: number;
  sensor: NictSedaFixtureSensor;
  channel: string;
  unit: 'fixture-unit';
  value: number;
  quality: 'synthetic_fixture';
}

export interface NictSedaSyntheticFixture {
  synthetic: true;
  format: 'PIXOVUE_SYNTHETIC_SEDA_V1';
  satellite: 'FIXTURE-H8' | 'FIXTURE-H9';
  observations: NictSedaFixtureObservation[];
}

const MAX_BYTES = 64 * 1024;
const MAX_OBSERVATIONS = 288;
const MAX_AGE_SECONDS = 7 * 86400;
const MAX_FUTURE_SECONDS = 300;
const HEADER = '# PIXOVUE_SYNTHETIC_SEDA_V1';

/** Deliberately hard-off until the official linked ASCII schema is verified. */
export function nictSedaEnabled(): false {
  return false;
}

export function nictSedaAutomationStatus(): NictSedaAutomationStatus {
  return 'not_confirmed';
}

/**
 * Parses only the invented, explicitly synthetic fixture syntax below:
 *
 *   # PIXOVUE_SYNTHETIC_SEDA_V1
 *   satellite=FIXTURE-H8
 *   product=fixture-only
 *   unit=fixture-unit
 *   1798200000 electron FIXTURE-E-CH-01 fixture-unit -0.25
 *
 * This is not an asserted NICT file format. Negative values are preserved.
 */
export function parseNictSedaSyntheticAscii(input: unknown, now: number): NictSedaSyntheticFixture | null {
  if (typeof input !== 'string' || input.length === 0 || input.length > MAX_BYTES || !Number.isSafeInteger(now)) return null;
  const lines = input.replace(/\r\n?/g, '\n').split('\n');
  if (lines[0] !== HEADER || lines.length < 5 || lines.length > MAX_OBSERVATIONS + 5) return null;

  const satellite = lines[1].slice('satellite='.length);
  if (!lines[1].startsWith('satellite=') || (satellite !== 'FIXTURE-H8' && satellite !== 'FIXTURE-H9')
    || lines[2] !== 'product=fixture-only' || lines[3] !== 'unit=fixture-unit') return null;

  const observations: NictSedaFixtureObservation[] = [];
  const unique = new Set<string>();
  for (const line of lines.slice(4)) {
    if (line === '') continue;
    const match = /^(\d{10}) (electron|proton) (FIXTURE-[EP]-CH-[A-Z0-9-]{1,12}) fixture-unit (-?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)$/.exec(line);
    if (!match) return null;
    const at = Number(match[1]);
    const sensor = match[2] as NictSedaFixtureSensor;
    const channel = match[3];
    const value = Number(match[4]);
    const key = `${sensor}:${at}:${channel}`;
    if (!Number.isSafeInteger(at) || at < now - MAX_AGE_SECONDS || at > now + MAX_FUTURE_SECONDS
      || !Number.isFinite(value) || Math.abs(value) > 1e12 || unique.has(key)) return null;
    unique.add(key);
    observations.push({ observedAt: at, sensor, channel, unit: 'fixture-unit', value, quality: 'synthetic_fixture' });
  }
  if (observations.length === 0 || observations.length > MAX_OBSERVATIONS) return null;
  observations.sort((a, b) => a.observedAt - b.observedAt || a.sensor.localeCompare(b.sensor) || a.channel.localeCompare(b.channel));
  return {
    synthetic: true,
    format: 'PIXOVUE_SYNTHETIC_SEDA_V1',
    satellite: satellite as NictSedaSyntheticFixture['satellite'],
    observations,
  };
}

/** Stable two-row display fixture. It is fictional and never enables live collection. */
export function nictSedaFixture(now: number): NictSedaSyntheticFixture | null {
  if (!Number.isSafeInteger(now)) return null;
  return {
    synthetic: true,
    format: 'PIXOVUE_SYNTHETIC_SEDA_V1',
    satellite: 'FIXTURE-H9',
    observations: [
      { observedAt: now - 300, sensor: 'electron', channel: 'FIXTURE-E-CH-01', unit: 'fixture-unit', value: -0.25, quality: 'synthetic_fixture' },
      { observedAt: now - 300, sensor: 'proton', channel: 'FIXTURE-P-CH-01', unit: 'fixture-unit', value: 1.5, quality: 'synthetic_fixture' },
    ],
  };
}
