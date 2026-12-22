export type RootName = 'A' | 'F' | 'K';
export type AddressFamily = 4 | 6;

export interface Measurement {
  readonly id: number;
  readonly root: RootName;
  readonly af: AddressFamily;
  readonly target: string;
  readonly interval: 240;
}

export const REGISTRY: readonly Measurement[] = Object.freeze([
  { id: 1009, root: 'A', af: 4, target: 'a.root-servers.net', interval: 240 },
  { id: 2009, root: 'A', af: 6, target: 'a.root-servers.net', interval: 240 },
  { id: 1004, root: 'F', af: 4, target: 'f.root-servers.net', interval: 240 },
  { id: 2004, root: 'F', af: 6, target: 'f.root-servers.net', interval: 240 },
  { id: 1001, root: 'K', af: 4, target: 'k.root-servers.net', interval: 240 },
  { id: 2001, root: 'K', af: 6, target: 'k.root-servers.net', interval: 240 },
]);

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === 'object' && value !== null && !Array.isArray(value);

/** Strictly validates metadata against the reviewed static registry. */
export function validateMeasurementMetadata(raw: unknown, expected: Measurement): boolean {
  if (!isRecord(raw)) return false;
  const status = raw.status;
  if (!isRecord(status)) return false;
  return raw.id === expected.id
    && raw.type === 'ping'
    && raw.af === expected.af
    && raw.target === expected.target
    && raw.interval === expected.interval
    && raw.is_public === true
    && raw.is_oneoff === false
    && status.id === 2
    && status.name === 'Ongoing';
}
