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

/** Canonical root service addresses from the IANA root server list. */
export const ROOT_TARGET_ADDRESSES: Readonly<Record<RootName, Readonly<Record<AddressFamily, string>>>> = Object.freeze({
  A: Object.freeze({ 4: '198.41.0.4', 6: '2001:503:ba3e::2:30' }),
  F: Object.freeze({ 4: '192.5.5.241', 6: '2001:500:2f::f' }),
  K: Object.freeze({ 4: '193.0.14.129', 6: '2001:7fd::1' }),
});

function canonicalIpv6(value: string): string | null {
  const text = value.toLowerCase();
  if (!/^[0-9a-f:]+$/.test(text) || (text.match(/::/g) ?? []).length > 1) return null;
  const compressed = text.includes('::');
  if (!compressed && (text.startsWith(':') || text.endsWith(':'))) return null;
  const [leftText = '', rightText = ''] = compressed ? text.split('::') : [text, ''];
  const left = leftText ? leftText.split(':') : [];
  const right = rightText ? rightText.split(':') : [];
  const validParts = [...left, ...right].every((part) => /^[0-9a-f]{1,4}$/.test(part));
  if (!validParts) return null;
  const missing = 8 - left.length - right.length;
  if (compressed ? missing < 1 : missing !== 0) return null;
  return [...left, ...Array(compressed ? missing : 0).fill('0'), ...right]
    .map((part) => Number.parseInt(part, 16).toString(16).padStart(4, '0')).join(':');
}

export function matchesMeasurementTargetAddress(value: unknown, expected: Measurement): boolean {
  if (typeof value !== 'string') return false;
  const address = ROOT_TARGET_ADDRESSES[expected.root][expected.af];
  return expected.af === 4 ? value === address : canonicalIpv6(value) === canonicalIpv6(address);
}

export function matchesMeasurementTargetName(value: unknown, expected: Measurement): boolean {
  return typeof value === 'string'
    && (value === expected.target || matchesMeasurementTargetAddress(value, expected));
}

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
