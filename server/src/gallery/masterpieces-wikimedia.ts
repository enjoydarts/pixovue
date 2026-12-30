import { SourceError } from "../types.ts";

export const WIKIMEDIA_USER_AGENT = "Pixovue/2.16.9 (+https://github.com/enjoydarts/pixovue)";
export const WIKIMEDIA_MIN_INTERVAL_MS = 6_000;
export const WIKIMEDIA_MAX_QIDS = 100;
export const WIKIMEDIA_MAXLAG_SECONDS = 5;
export const WIKIMEDIA_MAX_RESPONSE_BYTES = 512_000;
// One entity can legitimately carry a large sitelink and claim set. Keep that
// case bounded while allowing oversized multi-entity batches to split below.
export const WIKIDATA_MAX_RESPONSE_BYTES = 2_097_152;
export const WIKIMEDIA_IMAGE_MAX_BYTES = 512 * 1024;
export const WIKIMEDIA_IMAGE_MAX_WIDTH = 1280;
export const WIKIMEDIA_IMAGE_MAX_HEIGHT = 800;
export const WIKIMEDIA_IMAGE_MIN_DIMENSION = 64;

export const VERIFIED_MASTERPIECE_SEEDS = [
  { qid: "Q12418", titleJa: "モナ・リザ" },
  { qid: "Q151047", titleJa: "ヴィーナスの誕生" },
  { qid: "Q328523", titleJa: "印象・日の出" },
  { qid: "Q219831", titleJa: "夜警" },
  { qid: "Q45585", titleJa: "星月夜" },
  { qid: "Q698487", titleJa: "接吻" },
  { qid: "Q185372", titleJa: "真珠の耳飾りの少女" },
  { qid: "Q252485", titleJa: "富嶽三十六景 神奈川沖浪裏" },
] as const;

export type WikidataRank = "preferred" | "normal" | "deprecated";
export type WikidataValue =
  | { kind: "entity"; id: string }
  | { kind: "string"; value: string }
  | { kind: "time"; time: string; precision: number; before: number; after: number; calendarModel?: string }
  | { kind: "other"; value: string };
export type WikidataStatement = {
  rank: WikidataRank;
  value: WikidataValue;
  qualifiers: Record<string, WikidataValue[]>;
};

type ThumbnailWidth = 330 | 500 | 960;
export type ThumbnailChoice = { url: string; width: number; height: number; requestedWidth: ThumbnailWidth };
export type CommonsRightsClassification = "manual-review" | "reject";
export type CommonsRightsEvidence = {
  classification: CommonsRightsClassification;
  reviewed: false;
  reasons: string[];
  licenseShortName?: string;
  licenseUrl?: string;
  usageTerms?: string;
  copyrighted?: boolean;
  attributionRequired?: boolean;
  restrictions?: string;
  artist?: string;
  credit?: string;
  revisionTemplates: string[];
};

export type MasterpiecePageviews = {
  period: { from: string; to: string };
  en: number | null;
  ja: number | null;
};

export type MasterpieceScore = {
  score: number | null;
  coverage: number;
  percentiles: { en: number | null; ja: number | null; sitelinks: number | null };
};

export type MasterpieceWikimediaCandidate = {
  qid: string;
  titleEn: string | null;
  titleJa: string | null;
  enwikiTitle: string | null;
  jawikiTitle: string | null;
  p18CurrentFile: string | null;
  sitelinks: number | null;
  claims: {
    p18: WikidataStatement[];
    p170: WikidataStatement[];
    p195: WikidataStatement[];
    p571: WikidataStatement[];
    p31: WikidataStatement[];
    p217: WikidataStatement[];
  };
  creatorLabels: Array<{ qid: string; en: string | null; ja: string | null; death: WikidataStatement[] }>;
  imageFile: string | null;
  commonsPageId: number | null;
  commonsRevisionId: number | null;
  commonsRevisionTimestamp: string | null;
  fileTimestamp: string | null;
  sha1: string | null;
  sourcePageUrl: string | null;
  thumbnail: ThumbnailChoice | null;
  rights: CommonsRightsEvidence;
  pageviews: MasterpiecePageviews;
  score: MasterpieceScore;
  warnings: string[];
};

export type WikimediaBackoffSource = "wikidata" | "wdqs" | "commons" | "pageviews";
export class WikimediaBackoffError extends Error {
  readonly source: WikimediaBackoffSource;
  readonly status: number;
  readonly retryAfter: number;
  readonly code: "http-backoff" | "maxlag";
  constructor(source: WikimediaBackoffSource, status: number, retryAfter: number,
              code: "http-backoff" | "maxlag") {
    super(`${source} ${code} (${status}, retry-after=${retryAfter})`);
    this.name = "WikimediaBackoffError";
    this.source = source;
    this.status = status;
    this.retryAfter = retryAfter;
    this.code = code;
  }
}

type Json = Record<string, unknown>;
type RequestOptions = { fetcher?: typeof fetch; minIntervalMs?: number; timeoutMs?: number; now?: Date };
type MasterpieceFetchOptions = RequestOptions & { pinnedFiles?: Readonly<Record<string, string>>; includePageviews?: boolean };
type RequestClient = {
  json(url: URL, source: WikimediaBackoffSource, maxBytes?: number, allowNotFound?: boolean): Promise<unknown | null>;
  bytes(url: URL, source: WikimediaBackoffSource, maxBytes: number): Promise<{ bytes: Uint8Array; contentType: string } | null>;
};

const ENTITY_ID = /^Q[1-9]\d{0,11}$/u;
const TEMPLATE_NAME = /\{\{\s*([^|}\n]+?)(?:\s*[|}])/gu;
const RIGHTS_DENY = /(?:\b(?:all rights reserved|in copyright|copyrighted|non.?commercial|no derivatives|no reuse|permission required|restricted access|fair use)\b|(?:\bcc[- ]?by(?:[- ](?:sa|nc|nd))*\b|creative commons attribution)|著作権あり|要許諾|利用制限|館内限定)/iu;
const RIGHTS_PD_CANDIDATE = /(?:public domain|\bpdm\b|\bpd[- ]?(?:art|old|mark)?\b|public-domain)/iu;
const WIKIDATA_API = "https://www.wikidata.org/w/api.php";
const WDQS_API = "https://query.wikidata.org/sparql";
const COMMONS_API = "https://commons.wikimedia.org/w/api.php";
const PAGEVIEWS_API = "https://wikimedia.org/api/rest_v1/metrics/pageviews/per-article";
const COMMONS_IMAGE_HOSTS = new Set(["upload.wikimedia.org", "thumb.wikimedia.org"]);

function object(value: unknown): Json | undefined {
  return value !== null && typeof value === "object" && !Array.isArray(value) ? value as Json : undefined;
}

function safeText(value: unknown, max = 512): string | undefined {
  if (typeof value !== "string") return undefined;
  const clean = value.replace(/[\p{Cc}\p{Cf}]/gu, " ").replace(/\s+/gu, " ").trim();
  return clean && clean.length <= max ? clean : undefined;
}

function positiveInteger(value: unknown, max = Number.MAX_SAFE_INTEGER): number | undefined {
  const number = typeof value === "number" ? value : typeof value === "string" && /^\d+$/u.test(value) ? Number(value) : NaN;
  return Number.isSafeInteger(number) && number > 0 && number <= max ? number : undefined;
}

function parseRetryAfter(value: string | null, now: Date): number {
  if (!value) return 0;
  const seconds = /^\d+$/u.test(value) ? Number(value) : Math.ceil((Date.parse(value) - now.getTime()) / 1000);
  return Number.isFinite(seconds) ? Math.min(86_400, Math.max(0, seconds)) : 0;
}

function boundedClient(options: RequestOptions = {}): RequestClient {
  const fetcher = options.fetcher ?? fetch;
  const minIntervalMs = Math.max(0, Math.min(60_000, Math.floor(options.minIntervalMs ?? WIKIMEDIA_MIN_INTERVAL_MS)));
  const timeoutMs = Math.max(1000, Math.min(15_000, Math.floor(options.timeoutMs ?? 8_000)));
  let lastRequestAt = 0;
  let requestTail: Promise<void> = Promise.resolve();

  const request = async (url: URL, source: WikimediaBackoffSource, maxBytes: number,
                         accept: string, allowNotFound = false): Promise<{ response: Response; body: Uint8Array } | null> => {
    const previous = requestTail;
    let release!: () => void;
    requestTail = new Promise<void>((resolve) => { release = resolve; });
    await previous;
    try {
      const remaining = minIntervalMs - (Date.now() - lastRequestAt);
      if (remaining > 0) await new Promise<void>((resolve) => setTimeout(resolve, remaining));
      const response = await fetcher(url.href, {
        method: "GET", redirect: "manual", signal: AbortSignal.timeout(timeoutMs),
        headers: { Accept: accept, "User-Agent": WIKIMEDIA_USER_AGENT },
      });
      lastRequestAt = Date.now();
      if (allowNotFound && response.status === 404) {
        await response.body?.cancel().catch(() => undefined);
        return null;
      }
      if (response.status === 429 || response.status === 503) {
        const retryAfter = parseRetryAfter(response.headers.get("Retry-After"), options.now ?? new Date());
        await response.body?.cancel().catch(() => undefined);
        throw new WikimediaBackoffError(source, response.status, retryAfter, "http-backoff");
      }
      if (response.status >= 300 && response.status < 400) {
        await response.body?.cancel().catch(() => undefined);
        throw new Error(`${source} redirect refused (${response.status})`);
      }
      if (!response.ok || !response.body) {
        await response.body?.cancel().catch(() => undefined);
        throw new SourceError(response.status, parseRetryAfter(response.headers.get("Retry-After"), options.now ?? new Date()));
      }
      const declaredRaw = response.headers.get("Content-Length");
      const declared = declaredRaw === null ? undefined : positiveInteger(declaredRaw, maxBytes);
      const contentEncoding = response.headers.get("Content-Encoding")?.trim().toLowerCase() ?? "identity";
      const identityEncoded = contentEncoding === "" || contentEncoding === "identity";
      if (declaredRaw !== null && declared === undefined) {
        await response.body.cancel().catch(() => undefined);
        throw new Error(`${source} response size rejected`);
      }
      const reader = response.body.getReader();
      const chunks: Uint8Array[] = [];
      let size = 0;
      try {
        for (;;) {
          const { done, value } = await reader.read();
          if (done) break;
          size += value.byteLength;
          if (size > maxBytes) {
            await reader.cancel().catch(() => undefined);
            throw new Error(`${source} response too large`);
          }
          chunks.push(value);
        }
      } finally { reader.releaseLock(); }
      const body = new Uint8Array(size);
      let offset = 0;
      for (const chunk of chunks) { body.set(chunk, offset); offset += chunk.length; }
      // Fetch transparently decodes gzip/br/deflate bodies. Content-Length is
      // still checked against the cap above, but only identity bytes can be
      // compared with the wire length after the response stream is consumed.
      if (identityEncoded && declared !== undefined && body.byteLength !== declared)
        throw new Error(`${source} content length mismatch`);
      return { response, body };
    } finally { release(); }
  };

  return {
    async json(url, source, maxBytes = WIKIMEDIA_MAX_RESPONSE_BYTES, allowNotFound = false) {
      const result = await request(url, source, maxBytes, "application/json", allowNotFound);
      if (!result) return null;
      let parsed: unknown;
      try { parsed = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(result.body)); }
      catch { throw new Error(`${source} invalid JSON`); }
      const root = object(parsed);
      if (root?.error && object(root.error)?.code === "maxlag") {
        const retryAfter = parseRetryAfter(result.response.headers.get("Retry-After"), options.now ?? new Date());
        throw new WikimediaBackoffError(source, 503, retryAfter, "maxlag");
      }
      if (root?.error) {
        const code = safeText(object(root.error)?.code, 80) ?? "unknown";
        throw new Error(`${source} API error (${code})`);
      }
      return parsed;
    },
    async bytes(url, source, maxBytes) {
      const result = await request(url, source, maxBytes, "image/jpeg");
      if (!result) return null;
      const contentType = result.response.headers.get("Content-Type")?.split(";", 1)[0]?.trim().toLowerCase() ?? "";
      return { bytes: result.body, contentType };
    },
  };
}

function qidList(values: readonly string[], max = WIKIMEDIA_MAX_QIDS): string[] {
  if (!Array.isArray(values) || values.length > max) throw new Error(`QID list exceeds ${max}`);
  const unique = [...new Set(values)];
  if (unique.some((value) => !ENTITY_ID.test(value))) throw new Error("invalid Wikidata QID");
  return unique;
}

function valueFrom(raw: unknown): WikidataValue | undefined {
  const snak = object(raw);
  if (!snak || snak.snaktype !== "value") return undefined;
  const data = object(snak.datavalue);
  if (!data) return undefined;
  const value = data.value;
  if (data.type === "wikibase-entityid") {
    const id = object(value)?.id;
    return typeof id === "string" && ENTITY_ID.test(id) ? { kind: "entity", id } : undefined;
  }
  if (data.type === "string" || data.type === "monolingualtext") {
    const text = typeof value === "string" ? value : object(value)?.text;
    const clean = safeText(text, 512);
    return clean ? { kind: "string", value: clean } : undefined;
  }
  if (data.type === "time") {
    const record = object(value);
    const time = safeText(record?.time, 40);
    const precision = positiveInteger(record?.precision, 14);
    const before = typeof record?.before === "number" && Number.isInteger(record.before) ? record.before : undefined;
    const after = typeof record?.after === "number" && Number.isInteger(record.after) ? record.after : undefined;
    if (!time || precision === undefined || before === undefined || after === undefined) return undefined;
    const calendarModel = safeText(record?.calendarmodel, 128);
    return { kind: "time", time, precision, before, after, calendarModel };
  }
  const clean = safeText(typeof value === "string" ? value : JSON.stringify(value), 512);
  return clean ? { kind: "other", value: clean } : undefined;
}

function statementList(entity: Json | undefined, property: string): WikidataStatement[] {
  const claims = object(entity?.claims);
  const statements = claims?.[property];
  if (!Array.isArray(statements)) return [];
  return statements.flatMap((raw): WikidataStatement[] => {
    const statement = object(raw);
    const rank = statement?.rank;
    if (!statement || (rank !== "preferred" && rank !== "normal" && rank !== "deprecated")) return [];
    const value = valueFrom(statement.mainsnak);
    if (!value) return [];
    const qualifiers: Record<string, WikidataValue[]> = {};
    const rawQualifiers = object(statement.qualifiers);
    if (rawQualifiers) for (const [key, values] of Object.entries(rawQualifiers)) {
      if (!/^P\d{1,7}$/u.test(key) || !Array.isArray(values)) continue;
      const clean = values.flatMap((entry) => {
        const parsed = valueFrom(entry);
        return parsed ? [parsed] : [];
      });
      if (clean.length) qualifiers[key] = clean.slice(0, 16);
    }
    return [{ rank, value, qualifiers }];
  });
}

function rankedValue(statements: readonly WikidataStatement[]): WikidataValue | undefined {
  const active = statements.filter((statement) => statement.rank !== "deprecated");
  return active.find((statement) => statement.rank === "preferred")?.value ?? active[0]?.value;
}

function entityId(value: WikidataValue | undefined): string | undefined {
  return value?.kind === "entity" ? value.id : undefined;
}

function label(entity: Json | undefined, language: "en" | "ja"): string | null {
  const labels = object(entity?.labels);
  return safeText(object(labels?.[language])?.value, 256) ?? null;
}

function sitelink(entity: Json | undefined, key: "enwiki" | "jawiki"): string | null {
  const links = object(entity?.sitelinks);
  return safeText(object(links?.[key])?.title, 256) ?? null;
}

function wikidataEntitiesUrl(ids: readonly string[]): URL {
  const url = new URL(WIKIDATA_API);
  url.search = new URLSearchParams({ action: "wbgetentities", ids: ids.join("|"), props: "claims|sitelinks|labels",
    languages: "en|ja", format: "json", formatversion: "2", maxlag: String(WIKIMEDIA_MAXLAG_SECONDS) }).toString();
  return url;
}

function mapEntities(value: unknown): Map<string, Json> {
  const root = object(value), entities = object(root?.entities), result = new Map<string, Json>();
  if (!entities) return result;
  for (const [id, raw] of Object.entries(entities)) {
    const entity = object(raw);
    if (ENTITY_ID.test(id) && entity && entity.missing === undefined) result.set(id, entity);
  }
  return result;
}

function timeYear(statements: readonly WikidataStatement[]): number | null {
  const value = rankedValue(statements);
  if (value?.kind !== "time") return null;
  const match = /^[+-](\d{4,})-/u.exec(value.time);
  if (!match) return null;
  const year = Number(match[1]) * (value.time.startsWith("-") ? -1 : 1);
  return Number.isSafeInteger(year) && year >= -10000 && year <= 9999 ? year : null;
}

function firstFile(statements: readonly WikidataStatement[]): string | null {
  const values = statements.filter((statement) => statement.rank !== "deprecated");
  const preferred = values.filter((statement) => statement.rank === "preferred");
  const choices = preferred.length ? preferred : values;
  for (const statement of choices) {
    if (statement.value.kind !== "string") continue;
    const value = statement.value.value.replace(/^File:/iu, "").trim();
    if (value && value.length <= 240 && !/[\p{Cc}\p{Cf}|]/u.test(value)) return value;
  }
  return null;
}

function commonsUrl(path: string, params: URLSearchParams): URL {
  const url = new URL(COMMONS_API);
  url.search = params.toString();
  if (!url.pathname.startsWith(path)) throw new Error("invalid Commons URL");
  return url;
}

function filePageTitle(file: string): string { return `File:${file.replace(/ /gu, "_")}`; }
function validCommonsFileName(file: string): boolean {
  return Boolean(file && file.length <= 240 && !/[\p{Cc}\p{Cf}|]/u.test(file));
}

function filePageUrl(file: string): string {
  return `https://commons.wikimedia.org/wiki/${encodeURIComponent(filePageTitle(file))}`;
}

// Wikimedia repeats the source basename after the width prefix.
const thumbnailPath = /^\/wikipedia\/commons\/thumb\/([a-f0-9])\/\1[a-f0-9]\/([^/]+)\/(330|500|960)px-\2$/u;

function thumbnailBasename(pathname: string, requestedWidth?: ThumbnailWidth): string | null {
  const parts = thumbnailPath.exec(pathname);
  if (!parts || (requestedWidth !== undefined && Number(parts[3]) !== requestedWidth)) return null;
  try {
    const basename = decodeURIComponent(parts[2]!);
    return /\.jpe?g$/iu.test(basename) && !/[\/\\\p{Cc}\p{Cf}]/u.test(basename) ? basename : null;
  } catch { return null; }
}

function safeThumbnail(value: unknown, widthValue: unknown, heightValue: unknown, requestedWidth: ThumbnailWidth,
  filename: string): ThumbnailChoice | null {
  const urlText = safeText(value, 1024);
  if (!urlText) return null;
  let url: URL;
  try { url = new URL(urlText); } catch { return null; }
  if (url.search) {
    const expected = new Map([
      ["utm_source", "commons.wikimedia.org"],
      ["utm_campaign", "imageinfo"],
      ["utm_content", "thumbnail"],
    ]);
    const entries = [...url.searchParams.entries()];
    if (entries.length !== expected.size || new Set(entries.map(([key]) => key)).size !== expected.size ||
        entries.some(([key, value]) => expected.get(key) !== value)) return null;
    url.search = "";
  }
  const width = positiveInteger(widthValue, 100_000), height = positiveInteger(heightValue, 100_000);
  if (!isSafeMasterpieceThumbnailUrl(url.href) ||
      thumbnailBasename(url.pathname, requestedWidth)?.replace(/_/gu, " ") !== filename ||
      !width || !height || width > requestedWidth ||
      width < WIKIMEDIA_IMAGE_MIN_DIMENSION || height < WIKIMEDIA_IMAGE_MIN_DIMENSION ||
      width > WIKIMEDIA_IMAGE_MAX_WIDTH || height > WIKIMEDIA_IMAGE_MAX_HEIGHT) return null;
  return { url: url.href, width, height, requestedWidth };
}

export function isSafeMasterpieceThumbnailUrl(value: unknown): value is string {
  if (typeof value !== "string" || value.length > 1024) return false;
  try {
    const url = new URL(value);
    return url.protocol === "https:" && COMMONS_IMAGE_HOSTS.has(url.hostname) && !url.username && !url.password && !url.port &&
      !url.search && !url.hash && thumbnailBasename(url.pathname) !== null;
  } catch { return false; }
}

function metadataText(metadata: Json | undefined, key: string): string | undefined {
  const value = object(metadata?.[key])?.value;
  if (typeof value !== "string") return undefined;
  return value.replace(/<[^>]{0,2048}>/gu, " ").replace(/&nbsp;/giu, " ").replace(/&amp;/giu, "&")
    .replace(/&quot;/giu, '"').replace(/&#39;|&apos;/giu, "'").replace(/&lt;/giu, "<").replace(/&gt;/giu, ">")
    .replace(/[\p{Cc}\p{Cf}]/gu, " ").replace(/\s+/gu, " ").trim();
}

function extMetadata(info: Json | undefined): Json | undefined { return object(info?.extmetadata); }

function templatesFromWikitext(content: unknown): string[] {
  if (typeof content !== "string" || content.length > 400_000) return [];
  const names = new Set<string>();
  for (const match of content.matchAll(TEMPLATE_NAME)) {
    const name = safeText(match[1], 120)?.replace(/_/gu, " ").toLowerCase();
    if (name) names.add(name);
    if (names.size >= 128) break;
  }
  return [...names].sort();
}

export function classifyWikimediaRights(metadata: Json | undefined, revisionTemplates: readonly string[] = []): CommonsRightsEvidence {
  const licenseShortName = metadataText(metadata, "LicenseShortName");
  const licenseUrl = metadataText(metadata, "LicenseUrl");
  const usageTerms = metadataText(metadata, "UsageTerms");
  const restrictions = metadataText(metadata, "Restrictions");
  const artist = metadataText(metadata, "Artist");
  const credit = metadataText(metadata, "Credit");
  const copyrightedRaw = metadataText(metadata, "Copyrighted")?.toLowerCase();
  const attributionRaw = metadataText(metadata, "AttributionRequired")?.toLowerCase();
  const copyrighted = copyrightedRaw === "true" ? true : copyrightedRaw === "false" ? false : undefined;
  const attributionRequired = attributionRaw === "true" ? true : attributionRaw === "false" ? false : undefined;
  const allTerms = [licenseShortName, licenseUrl, usageTerms, restrictions, ...revisionTemplates].filter(Boolean).join(" ");
  const reasons = new Set<string>();
  let reject = false;
  if (copyrighted === true || RIGHTS_DENY.test(allTerms)) { reasons.add("restrictive-or-copyrighted-indicator"); reject = true; }
  if (attributionRequired && !artist && !credit) { reasons.add("required-attribution-missing"); reject = true; }
  if (!licenseShortName) reasons.add("license-label-missing");
  if (!usageTerms) reasons.add("usage-terms-missing");
  if (!licenseUrl) reasons.add("license-url-missing");
  if (copyrighted === undefined) reasons.add("copyrighted-flag-missing");
  if (restrictions === undefined) reasons.add("restrictions-field-missing");
  if (!revisionTemplates.length) reasons.add("revision-template-evidence-missing");
  if (RIGHTS_PD_CANDIDATE.test(allTerms)) reasons.add("public-domain-claim-needs-individual-review");
  if (!reject) reasons.add("manual-rights-review-required");
  return {
    classification: reject ? "reject" : "manual-review", reviewed: false, reasons: [...reasons],
    licenseShortName, licenseUrl, usageTerms, copyrighted, attributionRequired, restrictions, artist, credit,
    revisionTemplates: [...new Set(revisionTemplates.map((name) => safeText(name, 120)?.toLowerCase()).filter((name): name is string => Boolean(name)))].slice(0, 128),
  };
}

function imageInfoUrl(files: readonly string[], width: ThumbnailWidth): URL {
  return commonsUrl("/w/api.php", new URLSearchParams({ action: "query", titles: files.map(filePageTitle).join("|"),
    prop: "imageinfo", iiprop: "url|size|mime|sha1|timestamp|extmetadata", iiurlwidth: String(width),
    iiextmetadatafilter: "LicenseShortName|LicenseUrl|UsageTerms|Copyrighted|Restrictions|AttributionRequired|Artist|Credit",
    format: "json", formatversion: "2", maxlag: String(WIKIMEDIA_MAXLAG_SECONDS) }));
}

type CommonsPage = { pageid: number | null; filename: string; info: Json; thumbnail: ThumbnailChoice | null };
function commonsPages(value: unknown, requestedWidth: ThumbnailWidth): CommonsPage[] {
  const root = object(value), query = object(root?.query), pages = query?.pages;
  if (!Array.isArray(pages)) return [];
  return pages.flatMap((raw): CommonsPage[] => {
    const page = object(raw), title = safeText(page?.title, 300), info = Array.isArray(page?.imageinfo) ? object(page.imageinfo[0]) : undefined;
    if (!page || !title || !info) return [];
    const filename = title.replace(/^File:/iu, "").replace(/_/gu, " ");
    const pageid = positiveInteger(page.pageid);
    const thumbnail = safeThumbnail(info.thumburl, info.thumbwidth, info.thumbheight, requestedWidth, filename);
    return [{ pageid: pageid ?? null, filename, info, thumbnail }];
  });
}

function extractRevisionPages(value: unknown): Map<number, { id: number | null; timestamp: string | null; templates: string[] }> {
  const query = object(object(value)?.query), pages = query?.pages;
  const result = new Map<number, { id: number | null; timestamp: string | null; templates: string[] }>();
  if (!Array.isArray(pages)) return result;
  for (const raw of pages) {
    const page = object(raw), pageid = positiveInteger(page?.pageid);
    const revisions = Array.isArray(page?.revisions) ? object(page.revisions[0]) : undefined;
    if (!pageid || !revisions) continue;
    const slots = object(revisions.slots), main = object(slots?.main);
    const content = main?.content ?? revisions.content;
    const id = positiveInteger(revisions.revid);
    const timestamp = safeText(revisions.timestamp, 32);
    result.set(pageid, { id: id ?? null, timestamp: timestamp ?? null, templates: templatesFromWikitext(content) });
  }
  return result;
}

function previousMonth(now: Date): { from: string; to: string } {
  const end = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), 0));
  const start = new Date(Date.UTC(end.getUTCFullYear(), end.getUTCMonth(), 1));
  const compact = (date: Date) => `${date.getUTCFullYear()}${String(date.getUTCMonth() + 1).padStart(2, "0")}${String(date.getUTCDate()).padStart(2, "0")}`;
  return { from: compact(start), to: compact(end) };
}

function pageviewsUrl(project: "en.wikipedia.org" | "ja.wikipedia.org", article: string, period: { from: string; to: string }): URL {
  const encodedArticle = encodeURIComponent(article.replace(/ /gu, "_"));
  return new URL(`${PAGEVIEWS_API}/${project}/all-access/user/${encodedArticle}/monthly/${period.from}/${period.to}`);
}

function pageviewCount(value: unknown, expectedMonth: string): number | null {
  const root = object(value), items = root?.items;
  if (!Array.isArray(items) || items.length !== 1) return null;
  const item = object(items[0]);
  if (item?.timestamp !== expectedMonth) return null;
  const views = item.views;
  return typeof views === "number" && Number.isSafeInteger(views) && views >= 0 ? views : null;
}

function scorePercentile(values: readonly (number | null)[]): Array<number | null> {
  const indices = values.flatMap((value, index) => value === null ? [] : [{ value: Math.log1p(value), index }]);
  const out: Array<number | null> = values.map(() => null);
  if (!indices.length) return out;
  indices.sort((a, b) => a.value - b.value || a.index - b.index);
  for (let start = 0; start < indices.length;) {
    let end = start + 1;
    while (end < indices.length && indices[end]!.value === indices[start]!.value) end++;
    const percentile = indices.length === 1 ? 0.5 : ((start + end - 1) / 2) / (indices.length - 1);
    for (let i = start; i < end; i++) out[indices[i]!.index] = percentile;
    start = end;
  }
  return out;
}

export function scoreWikimediaCandidates(candidates: readonly Pick<MasterpieceWikimediaCandidate, "pageviews" | "sitelinks">[]): MasterpieceScore[] {
  const metrics: Array<["en" | "ja" | "sitelinks", number, Array<number | null>]> = [
    ["en", 0.45, scorePercentile(candidates.map((candidate) => candidate.pageviews.en))],
    ["ja", 0.35, scorePercentile(candidates.map((candidate) => candidate.pageviews.ja))],
    ["sitelinks", 0.20, scorePercentile(candidates.map((candidate) => candidate.sitelinks))],
  ];
  return candidates.map((_, index) => {
    let weighted = 0, weight = 0;
    const percentiles = { en: null as number | null, ja: null as number | null, sitelinks: null as number | null };
    for (const [key, metricWeight, values] of metrics) {
      const value = values[index] ?? null;
      percentiles[key] = value;
      if (value !== null) { weighted += value * metricWeight; weight += metricWeight; }
    }
    return { score: weight ? weighted / weight : null, coverage: weight, percentiles };
  });
}

async function wbgetentities(client: RequestClient, ids: readonly string[]): Promise<Map<string, Json>> {
  const out = new Map<string, Json>();
  // All sitelinks are required for the popularity metric. Batch at most eight,
  // then split only on an explicit body-size failure. Every request still goes
  // through the shared serialized rate limiter and has a hard 2 MiB cap.
  for (let i = 0; i < ids.length; i += 8) {
    const pending: string[][] = [ids.slice(i, i + 8)];
    while (pending.length) {
      const batch = pending.shift()!;
      try {
        const value = await client.json(wikidataEntitiesUrl(batch), "wikidata", WIKIDATA_MAX_RESPONSE_BYTES);
        for (const [id, entity] of mapEntities(value)) out.set(id, entity);
      } catch (error) {
        const oversized = error instanceof Error &&
          (error.message === "wikidata response too large" || error.message === "wikidata response size rejected");
        if (!oversized || batch.length < 2) throw error;
        const middle = Math.ceil(batch.length / 2);
        pending.unshift(batch.slice(middle), batch.slice(0, middle));
      }
    }
  }
  return out;
}

function sourceDate(info: Json, key: string): string | null { return safeText(info[key], 32) ?? null; }

function sameCommonsFileVersion(primary: CommonsPage, fallback: CommonsPage): boolean {
  const sha1 = safeText(primary.info.sha1, 40);
  const timestamp = sourceDate(primary.info, "timestamp");
  return primary.pageid !== null && primary.pageid === fallback.pageid &&
    Boolean(sha1 && sha1 === fallback.info.sha1) &&
    timestamp !== null && timestamp === sourceDate(fallback.info, "timestamp");
}

function emptyRights(reason: string): CommonsRightsEvidence {
  return { classification: "manual-review", reviewed: false, reasons: [reason], revisionTemplates: [] };
}

export async function fetchMasterpieceWikimedia(qids: readonly string[] = VERIFIED_MASTERPIECE_SEEDS.map((seed) => seed.qid),
  options: MasterpieceFetchOptions = {}): Promise<MasterpieceWikimediaCandidate[]> {
  const ids = qidList(qids);
  const now = options.now ?? new Date();
  const client = boundedClient(options);
  const entities = await wbgetentities(client, ids);
  const works = ids.map((qid) => {
    const entity = entities.get(qid);
    const p18 = statementList(entity, "P18");
    const preferred = p18.filter((statement) => statement.rank === "preferred");
    return {
      qid, entity, p18, p170: statementList(entity, "P170"), p195: statementList(entity, "P195"),
      p571: statementList(entity, "P571"), p31: statementList(entity, "P31"), p217: statementList(entity, "P217"),
      currentFile: firstFile(preferred.length ? preferred : p18),
      file: options.pinnedFiles?.[qid] ?? firstFile(preferred.length ? preferred : p18),
    };
  });
  const creatorIds = [...new Set(works.flatMap((work) => work.p170.filter((statement) => statement.rank !== "deprecated")
    .map((statement) => entityId(statement.value)).filter((id): id is string => Boolean(id))))];
  const creatorEntities = creatorIds.length ? await wbgetentities(client, creatorIds) : new Map<string, Json>();
  const files = [...new Set(works.flatMap((work) => work.file ? [work.file] : []))];
  let pages = new Map<string, CommonsPage>();
  let revisions = new Map<number, { id: number | null; timestamp: string | null; templates: string[] }>();
  if (files.length) {
    const allPages: CommonsPage[] = [];
    for (let i = 0; i < files.length; i += 50) {
      const fileBatch = files.slice(i, i + 50);
      const batch = commonsPages(await client.json(imageInfoUrl(fileBatch, 960), "commons"), 960);
      const byTitle = new Map(batch.map((page) => [page.filename, page]));
      let fallbackFiles = batch.filter((page) => !page.thumbnail).map((page) => page.filename);
      for (const width of [500, 330] as const) {
        if (!fallbackFiles.length) break;
        const fallback = commonsPages(await client.json(imageInfoUrl(fallbackFiles, width), "commons"), width);
        const requestedFiles = new Set(fallbackFiles);
        fallbackFiles = [];
        for (const page of fallback) {
          const prior = byTitle.get(page.filename);
          if (!requestedFiles.has(page.filename) || !prior || !sameCommonsFileVersion(prior, page)) continue;
          if (page.thumbnail) byTitle.set(page.filename, { ...prior, thumbnail: page.thumbnail });
          else if (width === 500 && (positiveInteger(page.info.thumbheight) ?? 0) > WIKIMEDIA_IMAGE_MAX_HEIGHT)
            fallbackFiles.push(page.filename);
        }
      }
      allPages.push(...byTitle.values());
    }
    pages = new Map(allPages.map((page) => [page.filename, page]));
    const pageIds = [...new Set(allPages.flatMap((page) => page.pageid ? [page.pageid] : []))];
    for (let i = 0; i < pageIds.length; i += 50) {
      const pageBatch = pageIds.slice(i, i + 50);
      const url = commonsUrl("/w/api.php", new URLSearchParams({ action: "query", pageids: pageBatch.join("|"), prop: "revisions",
        rvprop: "ids|timestamp|content", rvslots: "main", format: "json", formatversion: "2",
        maxlag: String(WIKIMEDIA_MAXLAG_SECONDS) }));
      for (const [pageId, revision] of extractRevisionPages(await client.json(url, "commons"))) revisions.set(pageId, revision);
    }
  }

  const period = previousMonth(now);
  const records: MasterpieceWikimediaCandidate[] = [];
  for (const work of works) {
    const page = work.file ? pages.get(work.file) : undefined;
    const revision = page?.pageid ? revisions.get(page.pageid) : undefined;
    const metadata = extMetadata(page?.info);
    const rights = metadata ? classifyWikimediaRights(metadata, revision?.templates ?? []) : emptyRights(work.file ? "commons-image-metadata-missing" : "p18-image-missing");
    const siteEn = sitelink(work.entity, "enwiki"), siteJa = sitelink(work.entity, "jawiki");
    const en = siteEn && options.includePageviews !== false ? pageviewCount(await client.json(pageviewsUrl("en.wikipedia.org", siteEn, period), "pageviews", 64_000, true), period.from) : null;
    const ja = siteJa && options.includePageviews !== false ? pageviewCount(await client.json(pageviewsUrl("ja.wikipedia.org", siteJa, period), "pageviews", 64_000, true), period.from) : null;
    const info = page?.info;
    const width = positiveInteger(info?.width), height = positiveInteger(info?.height);
    const warnings: string[] = [];
    if (!work.entity) warnings.push("wikidata-entity-missing");
    if (!work.currentFile) warnings.push("p18-image-missing");
    if (options.pinnedFiles?.[work.qid] && work.currentFile !== options.pinnedFiles[work.qid]) warnings.push("p18-file-changed");
    if (!page) warnings.push("commons-file-missing");
    if (page && !page.thumbnail) warnings.push("no-fitting-330-500-or-960-thumbnail");
    if (!revision) warnings.push("commons-revision-missing");
    if (timeYear(work.p571) === null && work.p571.length) warnings.push("creation-time-unparsed");
    const creatorLabels = work.p170.flatMap((statement) => {
      const id = entityId(statement.value), entity = id ? creatorEntities.get(id) : undefined;
      return id ? [{ qid: id, en: label(entity, "en"), ja: label(entity, "ja"), death: statementList(entity, "P570") }] : [];
    });
    records.push({
      qid: work.qid, titleEn: label(work.entity, "en"),
      titleJa: label(work.entity, "ja") ?? VERIFIED_MASTERPIECE_SEEDS.find((seed) => seed.qid === work.qid)?.titleJa ?? null,
      enwikiTitle: siteEn, jawikiTitle: siteJa,
      p18CurrentFile: work.currentFile,
      sitelinks: work.entity ? Object.keys(object(work.entity.sitelinks) ?? {}).length : null,
      claims: { p18: work.p18, p170: work.p170, p195: work.p195, p571: work.p571, p31: work.p31, p217: work.p217 },
      creatorLabels, imageFile: work.file, commonsPageId: page?.pageid ?? null, commonsRevisionId: revision?.id ?? null,
      commonsRevisionTimestamp: revision?.timestamp ?? null, fileTimestamp: sourceDate(info ?? {}, "timestamp"),
      sha1: safeText(info?.sha1, 40) ?? null, sourcePageUrl: work.file ? filePageUrl(work.file) : null,
      thumbnail: page?.thumbnail ?? null, rights, pageviews: { period, en, ja },
      score: { score: null, coverage: 0, percentiles: { en: null, ja: null, sitelinks: null } }, warnings,
      // Retain metadata dimensions in a warning-free, bounded description for operator diagnostics only.
      ...(width && height && (width < 64 || height < 64) ? { warnings: [...warnings, "source-image-below-minimum"] } : {}),
    });
  }
  const scores = scoreWikimediaCandidates(records);
  return records.map((record, index) => ({ ...record, score: scores[index]! }));
}

export async function readMasterpieceWikimedia(qid: string, pinnedFile: string, options: RequestOptions = {}) {
  const file = pinnedFile.replace(/^File:/iu, "").trim();
  if (!ENTITY_ID.test(qid) || !validCommonsFileName(file)) throw new Error("invalid pinned Commons file");
  const [candidate] = await fetchMasterpieceWikimedia([qid], { ...options, pinnedFiles: { [qid]: file }, includePageviews: false });
  if (!candidate) throw new Error("pinned Wikimedia candidate missing");
  return candidate;
}

export async function readMasterpieceThumbnailVariant(file: string, width: ThumbnailWidth, options: RequestOptions = {}): Promise<{
  thumbnail: ThumbnailChoice;
  commonsPageId: number;
  sha1: string | null;
  fileTimestamp: string | null;
} | null> {
  const normalizedFile = file.replace(/^File:/iu, "").replace(/_/gu, " ").trim();
  if (!validCommonsFileName(normalizedFile)) throw new Error("invalid pinned Commons file");
  const client = boundedClient(options);
  const result = commonsPages(await client.json(imageInfoUrl([normalizedFile], width), "commons"), width)
    .find((page) => page.filename === normalizedFile);
  if (!result?.thumbnail || !result.pageid) return null;
  return {
    thumbnail: result.thumbnail,
    commonsPageId: result.pageid,
    sha1: safeText(result.info.sha1, 40) ?? null,
    fileTimestamp: sourceDate(result.info, "timestamp"),
  };
}

export async function discoverMasterpieceQids(artistQids: readonly string[], options: RequestOptions & { limit?: number } = {}) {
  const artists = qidList(artistQids, 50);
  if (!artists.length) throw new Error("WDQS discovery requires operator-provided artist QIDs");
  const limit = Math.max(1, Math.min(WIKIMEDIA_MAX_QIDS, Math.floor(options.limit ?? WIKIMEDIA_MAX_QIDS)));
  const client = boundedClient(options);
  const creatorValues = artists.map((id) => `wd:${id}`).join(" ");
  const query = `SELECT DISTINCT ?work ?links WHERE { VALUES ?artist { ${creatorValues} } VALUES ?workType { wd:Q3305213 wd:Q11060274 wd:Q860861 } ?work wdt:P170 ?artist ; wdt:P18 ?image ; wikibase:sitelinks ?links ; wdt:P31/wdt:P279* ?workType . } ORDER BY DESC(?links) ?work LIMIT ${limit}`;
  const url = new URL(WDQS_API);
  url.search = new URLSearchParams({ query, format: "json", maxlag: String(WIKIMEDIA_MAXLAG_SECONDS) }).toString();
  const value = object(await client.json(url, "wdqs", WIKIMEDIA_MAX_RESPONSE_BYTES));
  const results = object(value?.results)?.bindings;
  if (!Array.isArray(results)) return [] as Array<{ qid: string; sitelinks: number | null }>;
  return results.flatMap((raw): Array<{ qid: string; sitelinks: number | null }> => {
    const binding = object(raw), work = object(binding?.work), links = object(binding?.links);
    const match = typeof work?.value === "string" ? /\/entity\/(Q[1-9]\d{0,11})$/u.exec(work.value) : null;
    if (!match) return [];
    const qid = match[1]!;
    const sitelinks = positiveInteger(links?.value);
    return [{ qid, sitelinks: sitelinks ?? null }];
  }).slice(0, limit);
}

export async function verifyMasterpieceThumbnail(thumbnail: ThumbnailChoice, fetcher: typeof fetch = fetch,
  minIntervalMs = WIKIMEDIA_MIN_INTERVAL_MS): Promise<{ bytes: number; width: number; height: number; sha256: string } | null> {
  if (!isSafeMasterpieceThumbnailUrl(thumbnail.url)) return null;
  const url = new URL(thumbnail.url);
  if (!thumbnailBasename(url.pathname, thumbnail.requestedWidth)) return null;
  if (minIntervalMs > 0) await new Promise<void>((resolve) => setTimeout(resolve, Math.min(60_000, minIntervalMs)));
  const response = await fetcher(url.href, { method: "GET", redirect: "manual", signal: AbortSignal.timeout(8_000),
    headers: { Accept: "image/jpeg", "User-Agent": WIKIMEDIA_USER_AGENT } });
  if (response.status === 429 || response.status === 503) {
    const retryAfter = parseRetryAfter(response.headers.get("Retry-After"), new Date());
    await response.body?.cancel().catch(() => undefined);
    throw new WikimediaBackoffError("commons", response.status, retryAfter, "http-backoff");
  }
  const contentLength = response.headers.get("Content-Length");
  const declared = contentLength === null ? undefined : positiveInteger(contentLength, WIKIMEDIA_IMAGE_MAX_BYTES);
  if (!response.ok || [301, 302, 303, 307, 308].includes(response.status) || !response.body ||
      response.headers.get("Content-Type")?.split(";", 1)[0]?.trim().toLowerCase() !== "image/jpeg" ||
      (contentLength !== null && declared === undefined)) {
    await response.body?.cancel().catch(() => undefined);
    return null;
  }
  const chunks: Uint8Array[] = [];
  let size = 0;
  const reader = response.body.getReader();
  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      size += value.byteLength;
      if (size > WIKIMEDIA_IMAGE_MAX_BYTES) { await reader.cancel().catch(() => undefined); return null; }
      chunks.push(value);
    }
  } finally { reader.releaseLock(); }
  if (declared !== undefined && size !== declared) return null;
  const bytes = new Uint8Array(size);
  let offset = 0;
  for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.length; }
  const inspected = inspectBaselineJpeg(bytes);
  if (!inspected || inspected.width !== thumbnail.width || inspected.height !== thumbnail.height) return null;
  const digest = await crypto.subtle.digest("SHA-256", bytes);
  return { bytes: size, ...inspected, sha256: [...new Uint8Array(digest)].map((byte) => byte.toString(16).padStart(2, "0")).join("") };
}

function inspectBaselineJpeg(data: Uint8Array): { width: number; height: number } | null {
  if (data.length < 16 || data.length > WIKIMEDIA_IMAGE_MAX_BYTES || data[0] !== 0xff || data[1] !== 0xd8 ||
      data[data.length - 2] !== 0xff || data[data.length - 1] !== 0xd9) return null;
  let offset = 2;
  let dimensions: { width: number; height: number } | null = null;
  while (offset + 4 <= data.length) {
    if (data[offset++] !== 0xff) return null;
    while (data[offset] === 0xff) offset++;
    const marker = data[offset++]!;
    if (marker === 0xda) return dimensions && offset + 2 < data.length ? dimensions : null;
    if (marker === 0xd8 || marker === 0xd9 || marker === 0 || marker === 1 || (marker >= 0xd0 && marker <= 0xd7)) return null;
    const length = (data[offset]! << 8) | data[offset + 1]!;
    if (length < 2 || offset + length > data.length) return null;
    if (marker >= 0xc0 && marker <= 0xcf && marker !== 0xc4 && marker !== 0xc8 && marker !== 0xcc) {
      if (marker !== 0xc0 || dimensions || length !== 17 || data[offset + 2] !== 8 || data[offset + 7] !== 3) return null;
      const height = (data[offset + 3]! << 8) | data[offset + 4]!;
      const width = (data[offset + 5]! << 8) | data[offset + 6]!;
      if (width < 64 || height < 64 || width > WIKIMEDIA_IMAGE_MAX_WIDTH || height > WIKIMEDIA_IMAGE_MAX_HEIGHT) return null;
      dimensions = { width, height };
    }
    offset += length;
  }
  return null;
}
