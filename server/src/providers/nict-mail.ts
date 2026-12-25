/**
 * Synthetic-only foundation for NICT SWC subscription mail.
 * No live MIME parser, route, persistence, or source enablement is wired here.
 */
export const NICT_MAIL_MAX_BYTES = 256 * 1024;
export type NictMailCategory = 'flare-start' | 'flare-report' | 'proton' | 'belt-electron' | 'daily' | 'weekly';
export interface NictMailPolicy {
  recipients: readonly string[];
  /** Populate only after a real NICT sample and aligned DMARC domain are verified. */
  senderDomains: readonly string[];
}
export interface NictSyntheticMailInput {
  synthetic: true;
  category: NictMailCategory;
  envelope: { from: string; to: string; rawSize: number };
  /** Ordered MIME fields, as preserved by a parser in a future adapter. */
  headers: readonly { name: string; value: string }[];
}
export interface NictMailReceipt {
  label: string;
  category: NictMailCategory;
  issuedAt: null;
  receivedAt: number;
}
const CATEGORY_LABELS: Record<NictMailCategory, string> = {
  'flare-start': '試験メール：太陽フレア開始速報',
  'flare-report': '試験メール：太陽フレア速報',
  proton: '試験メール：プロトン現象',
  'belt-electron': '試験メール：放射線帯電子増大',
  daily: '試験メール：日報',
  weekly: '試験メール：週報',
};

function normalizeAddress(value: unknown): string | null {
  if (typeof value !== 'string') return null;
  const address = value.trim().toLowerCase();
  if (address.length > 254 || /[\s<>(),;:\\[\]]/.test(address)) return null;
  const at = address.lastIndexOf('@');
  if (at <= 0 || at === address.length - 1) return null;
  const local = address.slice(0, at);
  const domain = address.slice(at + 1);
  if (local.length > 64 || !/^[a-z0-9.!#$%&'*+/=?^_`{|}~-]+$/i.test(local)) return null;
  if (!/^(?=.{1,253}$)[a-z0-9](?:[a-z0-9.-]*[a-z0-9])?$/i.test(domain)
    || domain.includes('..') || domain.split('.').some((part) => !part || part.length > 63)) return null;
  return address;
}

function firstAuthenticationResults(headers: readonly { name: string; value: string }[]): string | null {
  const first = headers.find((header) => header.name.toLowerCase() === 'authentication-results');
  if (!first || first.value.length > 4096 || /[\r\n]/.test(first.value)) return null;
  return first.value;
}

function hasCloudflareDmarcPass(value: string): boolean {
  const separator = value.indexOf(';');
  if (separator < 1 || value.slice(0, separator).trim().toLowerCase() !== 'mx.cloudflare.net') return false;
  const clauses = value.slice(separator + 1).split(';').map((part) => part.trim().toLowerCase());
  const dmarc = clauses.filter((part) => /^dmarc\s*=/.test(part));
  return dmarc.length === 1 && /^dmarc\s*=\s*pass(?:\s|$)/.test(dmarc[0] ?? '');
}

function matchesDomain(domain: string, allowlist: readonly string[]): boolean {
  return allowlist.some((item) => item.trim().toLowerCase().replace(/^\.+|\.+$/g, '') === domain);
}

/**
 * Synthetic envelope/auth validation only. No MIME is parsed, and real mail
 * cannot pass because synthetic: true is mandatory. Raw content and addresses
 * are not returned or persisted.
 */
export function normalizeNictMailFixture(
  input: unknown,
  policy: NictMailPolicy,
  receivedAt: number,
): NictMailReceipt | null {
  if (!Number.isSafeInteger(receivedAt) || receivedAt < 0 || !input || typeof input !== 'object' || Array.isArray(input)) return null;
  const value = input as Partial<NictSyntheticMailInput>;
  if (value.synthetic !== true || !value.envelope || !Array.isArray(value.headers) || value.headers.length > 200
    || typeof value.category !== 'string' || !Object.hasOwn(CATEGORY_LABELS, value.category)) return null;
  const from = normalizeAddress(value.envelope.from);
  const to = normalizeAddress(value.envelope.to);
  const rawSize = value.envelope.rawSize;
  if (!from || !to || typeof rawSize !== 'number' || !Number.isSafeInteger(rawSize) || rawSize < 1 || rawSize > NICT_MAIL_MAX_BYTES) return null;
  const allowedRecipients = policy.recipients.map(normalizeAddress).filter((item): item is string => item !== null);
  if (!allowedRecipients.includes(to)) return null;
  const senderDomain = from.slice(from.lastIndexOf('@') + 1);
  if (!matchesDomain(senderDomain, policy.senderDomains)) return null;
  const headers: { name: string; value: string }[] = [];
  for (const header of value.headers) {
    if (!header || typeof header.name !== 'string' || typeof header.value !== 'string'
      || header.name.length > 100 || header.value.length > 4096 || !/^[a-z0-9-]+$/i.test(header.name)) return null;
    headers.push({ name: header.name, value: header.value });
  }
  const auth = firstAuthenticationResults(headers);
  if (!auth || !hasCloudflareDmarcPass(auth)) return null;
  const category = value.category as NictMailCategory;
  return { label: CATEGORY_LABELS[category], category, issuedAt: null, receivedAt };
}

/** Two synthetic examples. Their event time is absent, so they must stay silent. */
export function nictMailFixture(nowEpochSeconds: number): readonly NictMailReceipt[] {
  if (!Number.isSafeInteger(nowEpochSeconds) || nowEpochSeconds < 0) return [];
  return [
    { label: CATEGORY_LABELS['flare-start'], category: 'flare-start', issuedAt: null, receivedAt: Math.max(0, nowEpochSeconds - 240) },
    { label: CATEGORY_LABELS.daily, category: 'daily', issuedAt: null, receivedAt: Math.max(0, nowEpochSeconds - 3600) },
  ];
}

export function nictMailIntakeEnabled(): false { return false; }
