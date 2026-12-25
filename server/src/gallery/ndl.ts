import type { GalleryCandidate, GalleryProvider, GalleryQuery } from "./model.ts";
import { requestJson } from "../types.ts";

const NDL_HOST = "dl.ndl.go.jp";
const ITEM_ID = "1879945";
const MANIFEST_URL = `https://${NDL_HOST}/api/iiif/${ITEM_ID}/manifest.json`;
const ITEM_URL = `https://${NDL_HOST}/pid/${ITEM_ID}`;
const PDM_URLS = new Set([
  "http://creativecommons.org/publicdomain/mark/1.0/",
  "https://creativecommons.org/publicdomain/mark/1.0/",
]);
const PDM_TEXT = /^(?:public domain mark(?:\s+1\.0)?|pdm(?:\s+1\.0)?)$/iu;
const IMAGE_PATH = new RegExp(`^/api/iiif/${ITEM_ID}/[A-Za-z0-9_-]{1,48}$`, "u");
const EXPLICIT_DENY = /(?:in copyright|all rights reserved|no reuse|not for reuse|restricted|permission required|limited access|closed access|利用制限|館内限定|要許諾)/iu;

type JsonObject = Record<string, unknown>;

function object(value: unknown): JsonObject | undefined {
  return value !== null && typeof value === "object" && !Array.isArray(value)
    ? value as JsonObject
    : undefined;
}

function plainText(value: unknown): string | undefined {
  if (typeof value === "string") return value.trim() || undefined;
  const record = object(value);
  if (!record) return undefined;
  for (const candidate of Object.values(record)) {
    if (typeof candidate === "string" && candidate.trim()) return candidate.trim();
    if (Array.isArray(candidate)) {
      const first = candidate.find((entry) => typeof entry === "string" && entry.trim());
      if (typeof first === "string") return first.trim();
    }
  }
  return undefined;
}

function values(value: unknown): unknown[] {
  return Array.isArray(value) ? value : value === undefined || value === null ? [] : [value];
}

function explicitPdm(manifest: JsonObject): boolean {
  const licenses = values(manifest.license).map((entry) => {
    if (typeof entry === "string") return entry.trim();
    return plainText(entry);
  }).filter((entry): entry is string => Boolean(entry));
  const metadata = values(manifest.metadata).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  // NDL IIIF currently uses a generic `license` URL for its API terms. The item-level
  // permission is carried by the `Access Restrictions` metadata field instead.
  const restrictionValues = metadata.flatMap((entry) => {
    const label = plainText(entry.label)?.toLowerCase() ?? "";
    return /^(?:rights?|license|licence|access restrictions?|access rights?|権利|利用条件)$/u.test(label)
      ? [plainText(entry.value)].filter((value): value is string => Boolean(value))
      : [];
  });
  if ([...licenses, ...restrictionValues].some((value) => EXPLICIT_DENY.test(value))) return false;
  if (licenses.some((license) => PDM_URLS.has(license) || PDM_TEXT.test(license))) return true;

  return metadata.some((entry) => {
    const label = plainText(entry.label)?.toLowerCase() ?? "";
    if (!/^(?:rights?|license|licence|access restrictions?|access rights?|権利|利用条件)$/u.test(label)) return false;
    const value = plainText(entry.value);
    return Boolean(value && (PDM_URLS.has(value) || PDM_TEXT.test(value)));
  });
}

function manifestLabel(manifest: JsonObject): string | undefined {
  const direct = plainText(manifest.label);
  if (direct) return direct;
  const metadata = values(manifest.metadata).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  for (const entry of metadata) {
    if (/^(?:title|タイトル)$/iu.test(plainText(entry.label) ?? "")) {
      const title = plainText(entry.value);
      if (title) return title;
    }
  }
  return undefined;
}

function manifestCreator(manifest: JsonObject): string | undefined {
  const metadata = values(manifest.metadata).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  for (const entry of metadata) {
    if (/^(?:creator|author|contributor|作成者|著者)$/iu.test(plainText(entry.label) ?? "")) {
      const creator = plainText(entry.value);
      if (creator) return creator;
    }
  }
  return undefined;
}

function safeImageService(value: unknown): string | undefined {
  const raw = typeof value === "string" ? value : plainText(value);
  if (!raw || raw.length > 512) return undefined;
  try {
    const url = new URL(raw);
    if (url.protocol !== "https:" || url.hostname !== NDL_HOST || url.username || url.password || url.port || url.search || url.hash
      || !IMAGE_PATH.test(url.pathname)) return undefined;
    return url.href.replace(/\/$/u, "");
  } catch {
    return undefined;
  }
}

function serviceId(resource: JsonObject): string | undefined {
  const service = values(resource.service).map(object).find(Boolean) as JsonObject | undefined;
  return safeImageService(service?.["@id"] ?? service?.id ?? resource.service);
}

function canvases(manifest: JsonObject): JsonObject[] {
  const sequences = values(manifest.sequences).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  const sequenceCanvases = sequences.flatMap((sequence) => values(sequence.canvases));
  if (sequenceCanvases.length) return sequenceCanvases.map(object).filter((entry): entry is JsonObject => Boolean(entry));
  // IIIF Presentation 3 uses `items` directly on a Manifest.
  return values(manifest.items).map(object).filter((entry): entry is JsonObject => Boolean(entry));
}

function canvasImage(canvas: JsonObject): string | undefined {
  const images = values(canvas.images).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  for (const annotation of images) {
    const resource = object(annotation.resource) ?? object(annotation.body) ?? {};
    const service = serviceId(resource);
    if (service) return `${service}/full/960,/0/default.jpg`;
  }
  const items = values(canvas.items).map(object).filter((entry): entry is JsonObject => Boolean(entry));
  for (const page of items) {
    const annotation = values(page.items).map(object).find(Boolean) as JsonObject | undefined;
    const resource = object(annotation?.body) ?? {};
    const service = serviceId(resource);
    if (service) return `${service}/full/960,/0/default.jpg`;
  }
  return undefined;
}

function positiveDimension(value: unknown): number | undefined {
  const number = typeof value === "number" ? value : typeof value === "string" ? Number(value) : NaN;
  return Number.isSafeInteger(number) && number > 0 && number <= 100_000 ? number : undefined;
}

function candidateFrom(manifestValue: unknown, query: GalleryQuery): GalleryCandidate | undefined {
  const manifest = object(manifestValue);
  if (!manifest || !explicitPdm(manifest)) return undefined;
  const title = manifestLabel(manifest);
  if (!title) return undefined;
  const available = canvases(manifest).flatMap((canvas) => {
    const imageUrl = canvasImage(canvas);
    if (!imageUrl) return [];
    const width = positiveDimension(canvas.width);
    const height = positiveDimension(canvas.height);
    // Skip tiny scans. The IIIF request asks the service for a 960px long edge.
    if ((width !== undefined && width < 640) || (height !== undefined && height < 420)) return [];
    return [{ imageUrl, width, height }];
  });
  if (!available.length) return undefined;
  const page = Math.max(1, Math.min(10, Math.floor(query.page) || 1));
  const selected = available[(page - 1) % Math.min(available.length, 10)]!;
  return {
    provider: "ndl",
    providerId: `${ITEM_ID}/${new URL(selected.imageUrl).pathname.split("/")[4]}`,
    title,
    creator: manifestCreator(manifest),
    institution: "国立国会図書館デジタルコレクション",
    country: "Japan",
    category: "historical-atlas",
    tags: ["日本", "歴史資料"],
    image: { url: selected.imageUrl },
    rights: { identifier: "PDM", url: "https://creativecommons.org/publicdomain/mark/1.0/" },
    metadataRights: "PDM 1.0 (NDL digital collection item manifest)",
    sourceUrl: ITEM_URL,
    description: `国立国会図書館デジタルコレクションのIIIF APIを利用。画像は${selected.width ?? "不明"}×${selected.height ?? "不明"}pxの資料ページから取得します。`,
  };
}

export function ndlProvider(): GalleryProvider {
  return {
    id: "ndl",
    imageHosts: [NDL_HOST],
    async search(query, fetcher) {
      // This reviewed seed is intentionally narrow. NDL search catalogs include mixed
      // third-party rights; only the exact item manifest and canvas are considered.
      if (query.theme !== "historical-atlas") return [];
      const manifest = await requestJson(MANIFEST_URL, {
        method: "GET",
        headers: { Accept: "application/json" },
        redirect: "manual",
      }, fetcher, 512_000, 8_000);
      const candidate = candidateFrom(manifest, query);
      return candidate ? [candidate] : [];
    },
  };
}
