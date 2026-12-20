export type Availability = 'ok' | 'partial' | 'stale' | 'unavailable';
export interface Envelope<T> {
  source: string;
  observedAt: string | null;
  fetchedAt: string;
  expiresAt: string;
  status: Availability;
  payload: T | null;
}

export function isoSeconds(date: Date): string {
  return date.toISOString().replace(/\.\d{3}Z$/, 'Z');
}

export function makeEnvelope<T>(source: string, observedAt: string, now: Date, ttlSeconds: number,
                                payload: T, status: 'ok' | 'partial' = 'ok'): Envelope<T> {
  const observed = new Date(observedAt);
  if (!Number.isFinite(observed.getTime()) || observed.getTime() > now.getTime()) {
    throw new Error('invalid observed time');
  }
  return { source, observedAt: isoSeconds(observed), fetchedAt: isoSeconds(now),
    expiresAt: isoSeconds(new Date(now.getTime() + ttlSeconds * 1000)), status, payload };
}

export function unavailable<T>(source: string, now: Date): Envelope<T> {
  return {source, observedAt: null, fetchedAt: isoSeconds(now),
    expiresAt: isoSeconds(new Date(now.getTime() + 60_000)), status: 'unavailable', payload: null};
}

export class SourceError extends Error {
  readonly status: number;
  readonly retryAfter: number;
  constructor(status: number, retryAfter = 0) {
    super(`source status ${status}`);
    this.status = status;
    this.retryAfter = retryAfter;
  }
}

export async function requestJson(url: string, init: RequestInit, fetcher: typeof fetch = fetch,
                                  maxBytes = 65_536, timeoutMs = 8_000): Promise<unknown> {
  const parsed = new URL(url);
  if (parsed.protocol !== 'https:' || parsed.username || parsed.password) throw new Error('invalid source URL');
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetcher(parsed.href, {...init, redirect: 'manual', signal: controller.signal});
    if (!response.ok) {
      const header = response.headers.get('Retry-After') ?? '0';
      const retry = /^\d+$/.test(header) ? Number(header) : Math.ceil((Date.parse(header) - Date.now()) / 1000);
      throw new SourceError(response.status, Number.isFinite(retry) ? Math.min(86_400, Math.max(0, retry)) : 0);
    }
    const contentLength = Number(response.headers.get('Content-Length'));
    if (contentLength > maxBytes || !response.body) throw new Error('invalid source body');
    const reader = response.body.getReader();
    const chunks: Uint8Array[] = [];
    let length = 0;
    for (;;) {
      const {done, value} = await reader.read();
      if (done) break;
      length += value.byteLength;
      if (length > maxBytes) { await reader.cancel(); throw new Error('source body too large'); }
      chunks.push(value);
    }
    const bytes = new Uint8Array(length);
    let offset = 0;
    for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.length; }
    return JSON.parse(new TextDecoder().decode(bytes));
  } finally { clearTimeout(timer); }
}
