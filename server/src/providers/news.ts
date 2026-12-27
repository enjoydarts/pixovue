import { makeEnvelope, requestJson, SourceError, type Envelope } from "../types.ts";

export type NewsPayload = {
  items: { id: string; title: string; summary: string; publisher: string; publishedAt: string | null; ingestedAt: string; excerpt?: true; part?: number; parts?: number; revision?: string }[];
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
  summary_part?: unknown;
  summary_parts?: unknown;
  summary_revision?: unknown;
};

const DEFAULT_ORIGIN = "https://api.sifto.net";
const MAX_ITEMS = 10;
// Up to ten 2048-character chunks, Go-escaped at up to six bytes per code point,
// plus titles and metadata. The downstream envelope has a separate, smaller limit.
const MAX_UPSTREAM_BYTES = 300_000;
const MAX_SUMMARY_BYTES = 8_192;
const MAX_RESPONSE_BYTES = 30_000;

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === "object" && !Array.isArray(value) ? value as Record<string, unknown> : null;
}

export function newsOrigin(env: NewsEnv): string | null {
  return validOrigin(env.SIFTO_API_ORIGIN ?? DEFAULT_ORIGIN);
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

// Keep complete content intact; never silently truncate an oversized article.
function boundedText(value: unknown, characters: number, bytes: number): string | null {
  if (typeof value !== "string" || !value.trim() || !value.isWellFormed()) return null;
  // Keep the accepted controls in sync with the firmware UTF-8 decoder.
  if (/[\u0000-\u0008\u000b\u000c\u000e-\u001f\u007f]/u.test(value)) return null;
  if ([...value].length > characters || new TextEncoder().encode(value).byteLength > bytes) return null;
  return value;
}

function legacyExcerpt(value: string): string | null {
  // Include closing quotation marks after a sentence terminator.
  // A period inside a URL or a decimal does not end a sentence.
  const matches = [...value.matchAll(/(?:[。！？!?．]|\.(?=[\s」』”’）)]|$))[」』”’）)]*/gu)];
  const last = matches.at(-1);
  return last && last.index !== undefined ? value.slice(0, last.index + last[0].length) : null;
}

export async function fetchNews(
  env: NewsEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
  options: { legacy?: boolean; continuation?: { id: string; part: number; revision: string } } = {},
): Promise<Envelope<NewsPayload> | null> {
  const token = env.SIFTO_NEWS_READ_TOKEN?.trim();
  const origin = newsOrigin(env);
  if (!token || !/^pxn_[A-Za-z0-9_-]{43}$/.test(token) || !origin || !Number.isFinite(now.getTime())) return null;
  const url = new URL("/api/integrations/pixovue/news", origin);
  const continuation = options.continuation;
  if (continuation) {
    if (options.legacy || !/^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$/.test(continuation.id) ||
        !Number.isSafeInteger(continuation.part) || continuation.part < 0 || !/^[0-9a-f]{64}$/.test(continuation.revision)) return null;
    url.searchParams.set("id", continuation.id); url.searchParams.set("part", String(continuation.part));
    url.searchParams.set("revision", continuation.revision);
  }
  try {
    const raw = object(await requestJson(url.href, {
      method: "GET",
      headers: { Authorization: `Bearer ${token}`, Accept: "application/json", ...(options.legacy ? {} : { "X-Pixovue-Summary": "paged" }) },
    }, fetcher, MAX_UPSTREAM_BYTES, 8_000));
    if (!raw || !Array.isArray(raw.items) || raw.items.length > MAX_ITEMS || (continuation && raw.items.length !== 1)) return null;
    const items: NewsPayload["items"] = [];
    let latest = -Infinity;
    for (const value of raw.items) {
      const item = object(value) as RawItem | null;
      const id = nonempty(item?.id, 95), title = boundedText(item?.title, 192, 768);
      const publisher = nonempty(item?.publisher, 96);
      const hasPage = item?.summary_part !== undefined || item?.summary_parts !== undefined || item?.summary_revision !== undefined;
      let page: {part:number;parts:number;revision:string} | undefined;
      if (hasPage) {
        const part = item?.summary_part, parts = item?.summary_parts, revision = item?.summary_revision;
        if (options.legacy || !Number.isSafeInteger(part) || !Number.isSafeInteger(parts) || (parts as number) > 0xffffffff ||
            (part as number) < 0 || (parts as number) < 1 || (part as number) >= (parts as number) ||
            typeof revision !== "string" || !/^[0-9a-f]{64}$/.test(revision) ||
            !id || !/^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$/.test(id)) continue;
        page = {part:part as number, parts:parts as number, revision};
        if (continuation ? id !== continuation.id || page.part !== continuation.part || page.revision !== continuation.revision : page.part !== 0) continue;
      } else if (continuation) continue;
      const rawSummary = item?.summary;
      let summary = typeof rawSummary === "string" && rawSummary.length && rawSummary.isWellFormed() &&
        !/[\u0000-\u0008\u000b\u000c\u000e-\u001f\u007f]/u.test(rawSummary) &&
        new TextEncoder().encode(rawSummary).byteLength <= MAX_SUMMARY_BYTES ? rawSummary : null;
      const chars = summary ? [...summary].length : 0;
      if (chars > 2048 || (page && page.part < page.parts - 1 && chars !== 2048)) continue;
      let excerpt = false;
      if (summary && !page && chars === 512) {
        summary = legacyExcerpt(summary);
        excerpt = true;
      }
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
      const candidate = { id, title, summary, publisher, publishedAt: canonicalPublished, ingestedAt: canonicalIngested,
        ...(excerpt ? { excerpt: true as const } : {}), ...(page ?? {}) };
      const single = makeEnvelope("sifto", new Date(ingestedAt).toISOString(), now, 900, { items: [candidate] });
      if (new TextEncoder().encode(JSON.stringify(single)).byteLength > MAX_RESPONSE_BYTES) continue;
      latest = Math.max(latest, ingestedAt);
      items.push(candidate);
    }
    if (!items.length) return null;
    items.sort((left, right) => Date.parse(right.ingestedAt) - Date.parse(left.ingestedAt) || right.id.localeCompare(left.id));
    // Keep the newest articles when JSON escaping would exceed the device's
    // 32 KiB receive buffer. Never cut an individual serialized item.
    const envelope = makeEnvelope("sifto", new Date(latest).toISOString(), now, 900, { items });
    while (items.length && new TextEncoder().encode(JSON.stringify(envelope)).byteLength > MAX_RESPONSE_BYTES) items.pop();
    return items.length ? envelope : null;
  } catch (error) {
    if (error instanceof SourceError) throw error;
    // Auth and upstream failures are intentionally not logged or reflected.
    return null;
  }
}
