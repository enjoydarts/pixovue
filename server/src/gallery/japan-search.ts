import type { GalleryCandidate, GalleryProvider, GalleryQuery, GalleryTheme } from "./model.ts";
import { requestJson } from "../types.ts";

const SEARCH_URL = "https://jpsearch.go.jp/api/item/search/tfam_art_db-default";
const RIGHTS_CC0 = "https://creativecommons.org/publicdomain/zero/1.0/";
const IMAGE_HOST = "www.fujibi.or.jp";

type JsonObject = Record<string, unknown>;

function object(value: unknown): JsonObject | undefined {
  return value !== null && typeof value === "object" && !Array.isArray(value)
    ? value as JsonObject
    : undefined;
}

function text(value: unknown): string | undefined {
  return typeof value === "string" && value.trim() ? value.trim() : undefined;
}

function strings(value: unknown): string[] {
  if (typeof value === "string") return value.trim() ? [value.trim()] : [];
  return Array.isArray(value) ? value.map(text).filter((entry): entry is string => Boolean(entry)) : [];
}

function boundedInt(value: number, fallback: number, maximum: number): number {
  return Number.isFinite(value) ? Math.max(1, Math.min(maximum, Math.floor(value))) : fallback;
}

function themeKeyword(theme: GalleryTheme): string {
  const keywords: Record<GalleryTheme, string> = {
    "fine-art": "絵画",
    "time-travel": "写真",
    "historical-atlas": "地図",
    "natural-history": "植物",
    "vintage-design": "デザイン",
    "japanese-heritage": "日本美術",
  };
  return keywords[theme];
}

function yearRange(date: string | undefined): { start?: number; end?: number } {
  if (!date) return {};
  const values = [...date.matchAll(/(?:^|\D)((?:1[0-9]{3}|20[0-9]{2}))(?!\d)/gu)].map((match) => Number(match[1]));
  return values.length ? { start: Math.min(...values), end: Math.max(...values) } : {};
}

function validMuseumImagePair(item: JsonObject, common: JsonObject): string | undefined {
  const id = text(item.id);
  const match = id?.match(/^tfam_art_db-(\d{1,8})$/u);
  if (!match || common.database !== "tfam_art_db") return undefined;

  const itemNumber = match[1]!.padStart(5, "0");
  const contentUrls = strings(common.contentsUrl);
  const sourcePath = `/webp/assets/images/artwork/source/${itemNumber}.jpg.webp`;
  const thumbnailPath = `/webp/assets/images/artwork/500x500/${itemNumber}.jpg.webp`;
  const matchesVerifiedPath = (value: string, path: string): boolean => {
    try {
      const url = new URL(value);
      return url.protocol === "https:" && url.hostname === IMAGE_HOST && url.port === "" &&
        !url.username && !url.password && url.search === "" && url.hash === "" && url.pathname === path;
    } catch {
      return false;
    }
  };
  const thumbnailUrls = strings(common.thumbnailUrl);
  if (!contentUrls.some((value) => matchesVerifiedPath(value, sourcePath)) ||
      !thumbnailUrls.some((value) => matchesVerifiedPath(value, thumbnailPath))) return undefined;

  // The JPS source is a WebP rendition. The verified corresponding device-sized
  // museum JPEG uses the same item number at the path without the /webp prefix.
  return `https://${IMAGE_HOST}/assets/images/artwork/500x500/${itemNumber}.jpg`;
}

function candidate(value: unknown, theme: GalleryTheme): GalleryCandidate | undefined {
  const item = object(value);
  const common = object(item?.common);
  if (!item || !common || common.access !== "PUBLIC" || common.contentsAccess !== "internet" ||
      common.contentsRightsType !== "cc0" || !strings(common.contentsType).includes("image")) return undefined;

  const imageUrl = validMuseumImagePair(item, common);
  const id = text(item.id);
  const title = text(common.title);
  const sourceUrl = text(common.linkUrl);
  if (!imageUrl || !id || !title || !sourceUrl) return undefined;
  let canonicalSourceUrl: string;
  try {
    const source = new URL(sourceUrl);
    const sourceMatch = source.pathname.match(/^\/collection\/artwork\/(\d{5})\/$/u);
    if (source.protocol !== "https:" || source.hostname !== IMAGE_HOST || source.port || source.username || source.password ||
        source.search || source.hash || !sourceMatch ||
        sourceMatch[1] !== id.slice("tfam_art_db-".length).padStart(5, "0")) return undefined;
    canonicalSourceUrl = source.href;
  } catch {
    return undefined;
  }

  const date = strings(common.temporal)[0];
  const years = yearRange(date);
  const creators = strings(common.contributor);
  const institution = "Tokyo Fuji Art Museum";
  return {
    provider: "japan-search",
    providerId: id,
    title,
    titleJa: title,
    creator: creators.find((creator) => /[A-Za-z]/u.test(creator)) ?? creators[0],
    creatorJa: creators.find((creator) => /[^\x00-\x7f]/u.test(creator)),
    creationDate: date,
    creationDateStart: years.start,
    creationDateEnd: years.end,
    description: text(common.description),
    institution,
    country: "Japan",
    category: theme,
    tags: strings(common.subCategory).slice(0, 8),
    image: { url: imageUrl },
    rights: { identifier: "CC0", url: RIGHTS_CC0, attribution: institution },
    sourceUrl: canonicalSourceUrl,
  };
}

export function japanSearchProvider(): GalleryProvider {
  return {
    id: "japan-search",
    // TFAM's API links redirect to the same museum's canonical host.
    imageHosts: [IMAGE_HOST, "fujibi.or.jp"],
    async search(query: GalleryQuery, fetcher: typeof fetch): Promise<GalleryCandidate[]> {
      const limit = boundedInt(query.limit, 5, 8);
      const page = boundedInt(query.page, 1, 50);
      const url = new URL(SEARCH_URL);
      url.searchParams.set("size", String(limit));
      url.searchParams.set("from", String((page - 1) * limit + 1));
      const keyword = query.search?.trim() || query.author?.trim() || themeKeyword(query.theme);
      url.searchParams.set("keyword", keyword.slice(0, 80));
      const root = object(await requestJson(url.href, {
        method: "GET",
        headers: { Accept: "application/json" },
        redirect: "manual",
      }, fetcher, 512_000, 8_000));
      const rows = Array.isArray(root?.list) ? root.list : [];
      const works: GalleryCandidate[] = [];
      for (const row of rows.slice(0, limit)) {
        const work = candidate(row, query.theme);
        if (!work) continue;
        if (query.dateFrom !== undefined && work.creationDateEnd !== undefined && work.creationDateEnd < query.dateFrom) continue;
        if (query.dateTo !== undefined && work.creationDateStart !== undefined && work.creationDateStart > query.dateTo) continue;
        if (query.author && !`${work.creator ?? ""} ${work.creatorJa ?? ""}`.toLowerCase().includes(query.author.toLowerCase())) continue;
        works.push(work);
      }
      return works;
    },
  };
}
