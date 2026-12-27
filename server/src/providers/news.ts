import { makeEnvelope, requestJson, SourceError, type Envelope } from "../types.ts";

export type NewsPayload = {
  items: { id: string; title: string; summary: string; publisher: string; publishedAt: string | null; ingestedAt: string }[];
};

/** Dedicated owner-scoped news reader token issued by Sifto. */
export interface NewsEnv {
  SIFTO_NEWS_READ_TOKEN?: string;
  SIFTO_API_ORIGIN?: string;
}

type RawItem = {
  id?: unknown;
  title?: unknown;
  publisher?: unknown;
  summary?: unknown;
  published_at?: unknown;
  ingested_at?: unknown;
};

const DEFAULT_ORIGIN = "https://api.sifto.net";
const MAX_ITEMS = 10;
// Sifto returns at most 512 Unicode characters. Four bytes per character
// preserves even supplementary-plane text without splitting UTF-8.
const MAX_SUMMARY_BYTES = 2048;
const MAX_RESPONSE_BYTES = 30_000;

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === "object" && !Array.isArray(value) ? value as Record<string, unknown> : null;
}

function validOrigin(value: string): string | null {
  try {
    const url = new URL(value);
    if (url.protocol !== "https:" || url.username || url.password || url.search || url.hash) return null;
    return url.origin;
  } catch { return null; }
}

function nonempty(value: unknown, max = 512): string | null {
  if (typeof value !== "string") return null;
  const cleaned = value.replace(/[\u0000-\u001f\u007f]+/g, " ").trim();
  if (!cleaned) return null;
  let result = "", size = 0;
  const encoder = new TextEncoder();
  for (const character of cleaned) {
    const bytes = encoder.encode(character).byteLength;
    if (size + bytes > max) break;
    result += character;
    size += bytes;
  }
  return result;
}

export async function fetchNews(
  env: NewsEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Envelope<NewsPayload> | null> {
  const token = env.SIFTO_NEWS_READ_TOKEN?.trim();
  const origin = validOrigin(env.SIFTO_API_ORIGIN ?? DEFAULT_ORIGIN);
  if (!token || !/^pxn_[A-Za-z0-9_-]{43}$/.test(token) || !origin || !Number.isFinite(now.getTime())) return null;
  const url = new URL("/api/integrations/pixovue/news", origin);
  try {
    const raw = object(await requestJson(url.href, {
      method: "GET",
      headers: { Authorization: `Bearer ${token}`, Accept: "application/json" },
    }, fetcher, 65_536, 8_000));
    if (!raw || !Array.isArray(raw.items) || raw.items.length > MAX_ITEMS) return null;
    const items: NewsPayload["items"] = [];
    let latest = -Infinity;
    for (const value of raw.items) {
      const item = object(value) as RawItem | null;
      const id = nonempty(item?.id, 95), title = nonempty(item?.title, 192);
      const publisher = nonempty(item?.publisher, 96);
      const summary = nonempty(item?.summary, MAX_SUMMARY_BYTES);
      const publishedAt = nonempty(item?.published_at);
      const parsedPublished = publishedAt ? Date.parse(publishedAt) : NaN;
      const rawIngested = item?.ingested_at;
      // Older Sifto responses have no intake timestamp. Keep compatibility by using
      // their published timestamp as the temporary ordering/freshness key.
      const ingestedAt = rawIngested === undefined || rawIngested === null
        ? parsedPublished
        : typeof rawIngested === "string" ? Date.parse(rawIngested) : NaN;
      if (!id || !title || !publisher || !summary || !Number.isFinite(ingestedAt)
          || ingestedAt > now.getTime() || now.getTime() - ingestedAt > 86_400_000
          || items.some(existing => existing.id === id)) continue;
      const canonicalIngested = new Date(ingestedAt).toISOString();
      const canonicalPublished = Number.isFinite(parsedPublished) && parsedPublished <= now.getTime()
        ? new Date(parsedPublished).toISOString() : null;
      latest = Math.max(latest, ingestedAt);
      items.push({ id, title, summary, publisher, publishedAt: canonicalPublished, ingestedAt: canonicalIngested });
    }
    if (!items.length) return null;
    items.sort((left, right) => Date.parse(right.ingestedAt) - Date.parse(left.ingestedAt) || right.id.localeCompare(left.id));
    // Keep the newest articles when JSON escaping would exceed the device's
    // 32 KiB receive buffer. Never cut an individual serialized item.
    const envelope = makeEnvelope("sifto", new Date(latest).toISOString(), now, 900, { items });
    while (items.length > 1 && new TextEncoder().encode(JSON.stringify(envelope)).byteLength > MAX_RESPONSE_BYTES) items.pop();
    return envelope;
  } catch (error) {
    if (error instanceof SourceError) throw error;
    // Auth and upstream failures are intentionally not logged or reflected.
    return null;
  }
}
