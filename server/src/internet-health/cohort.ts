import type { AddressFamily } from './registry.ts';

export interface Probe {
  id: number;
  country: string;
  af: AddressFamily;
  asn: number | null;
  metadataAt: number;
}

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === 'object' && value !== null && !Array.isArray(value);
const validCountry = (value: unknown): value is string => typeof value === 'string' && /^[A-Z]{2}$/.test(value);
const validAsn = (value: unknown): value is number => Number.isSafeInteger(value) && (value as number) > 0;
function validStatusSince(value: unknown, metadataAt: number): boolean {
  if (typeof value !== 'string' || !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?Z$/.test(value)) return false;
  const parsed = Date.parse(value);
  return Number.isFinite(parsed) && parsed > 0 && parsed <= metadataAt * 1000;
}

/** Strictly extracts eligible public, connected probes for one country and AF. */
export function parseProbes(raw: unknown, country: string, af: AddressFamily, metadataAt: number): Probe[] {
  if (!isRecord(raw) || !Array.isArray(raw.results) || !validCountry(country) || !Number.isSafeInteger(metadataAt)) return [];
  const byId = new Map<number, Probe>();
  const conflicts = new Set<number>();
  for (const row of raw.results) {
    if (!isRecord(row) || row.is_public !== true || row.country_code !== country) continue;
    const status = row.status;
    if (!isRecord(status) || status.id !== 1 || status.name !== 'Connected'
        || !validStatusSince(status.since, metadataAt) || !Number.isSafeInteger(row.status_since)
        || (row.status_since as number) <= 0 || (row.status_since as number) > metadataAt) continue;
    if (!Number.isSafeInteger(row.id) || typeof row[`address_v${af}`] !== 'string' || !row[`address_v${af}`]) continue;
    const asnRaw = row[`asn_v${af}`];
    if (asnRaw !== null && !validAsn(asnRaw)) continue;
    const probe = { id: row.id as number, country, af, asn: asnRaw === null ? null : asnRaw as number, metadataAt };
    const previous = byId.get(probe.id);
    if (previous && previous.asn !== probe.asn) conflicts.add(probe.id);
    else byId.set(probe.id, probe);
  }
  return [...byId.values()].filter((probe) => !conflicts.has(probe.id));
}

/** Deterministic bounded cohort; never rotates in response to observation failures. */
export function selectCohort(
  raw: unknown,
  country: string,
  af: AddressFamily,
  metadataAt: number,
  cap = 20,
  perAsn = 4,
): Probe[] {
  if (!Number.isSafeInteger(cap) || cap < 0 || !Number.isSafeInteger(perAsn) || perAsn < 1) return [];
  const candidates = parseProbes(raw, country, af, metadataAt)
    .sort((a, b) => (a.asn ?? Number.MAX_SAFE_INTEGER) - (b.asn ?? Number.MAX_SAFE_INTEGER) || a.id - b.id);
  const counts = new Map<number, number>();
  const selected: Probe[] = [];
  for (const probe of candidates) {
    if (selected.length >= cap) break;
    // ASN-null probes are omitted from diversity evidence and therefore from a stable cohort.
    if (probe.asn === null) continue;
    const count = counts.get(probe.asn) ?? 0;
    if (count >= perAsn) continue;
    counts.set(probe.asn, count + 1);
    selected.push(probe);
  }
  return selected;
}

export function cohortVersion(probes: readonly Probe[], measurementId: number): string {
  const canonical = [...probes].sort((a, b) => a.id - b.id)
    .map((probe) => `${probe.id}:${probe.asn ?? ''}:${probe.country}:${probe.af}`).join('|');
  // Stable compact FNV-1a fingerprint; callers pair it with the measurement id.
  let hash = 0x811c9dc5;
  for (const char of `${measurementId}|${canonical}`) {
    hash ^= char.charCodeAt(0);
    hash = Math.imul(hash, 0x01000193) >>> 0;
  }
  return hash.toString(16).padStart(8, '0');
}
