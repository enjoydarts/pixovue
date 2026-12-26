import type { GalleryCandidate, GalleryProvider, GalleryQuery, GalleryTheme } from "./model.ts";
import { requestJson, SourceError } from "../types.ts";
import { japanSearchProvider } from "./japan-search.ts";
import { ndlProvider } from "./ndl.ts";

const EUROPEANA_SEARCH = "https://api.europeana.eu/record/v2/search.json";
const AIC_SEARCH = "https://api.artic.edu/api/v1/artworks/search";
const MET_SEARCH = "https://collectionapi.metmuseum.org/public/collection/v1.1/search";
const MET_OBJECT = "https://collectionapi.metmuseum.org/public/collection/v1/objects/";
const RIGHTS_CC0 = "http://creativecommons.org/publicdomain/zero/1.0/";
const RIGHTS_PDM = "http://creativecommons.org/publicdomain/mark/1.0/";
const AIC_RIGHTS = "https://www.artic.edu/open-access/open-access-images";
const MET_RIGHTS = "https://www.metmuseum.org/about-the-met/policies-and-documents/open-access";
const CLEVELAND_RIGHTS = "https://www.clevelandart.org/open-access";

type JsonObject = Record<string, unknown>;

function record(value: unknown): JsonObject | undefined {
  return value !== null && typeof value === "object" && !Array.isArray(value)
    ? value as JsonObject
    : undefined;
}

function string(value: unknown): string | undefined {
  return typeof value === "string" && value.trim() ? value.trim() : undefined;
}

function strings(value: unknown): string[] {
  if (typeof value === "string") return value.trim() ? [value.trim()] : [];
  return Array.isArray(value) ? value.map(string).filter((item): item is string => Boolean(item)) : [];
}

function positiveInt(value: number, fallback: number, max: number): number {
  return Number.isFinite(value) ? Math.max(1, Math.min(max, Math.floor(value))) : fallback;
}

function years(value?: string): { start?: number; end?: number } {
  if (!value) return {};
  const found = [...value.matchAll(/(?:^|\D)((?:1[0-9]{3}|20[0-9]{2}))(?!\d)/g)]
    .map((match) => Number(match[1]));
  if (!found.length) return {};
  return { start: Math.min(...found), end: Math.max(...found) };
}

function safeImageUrl(value: unknown, allowedHosts: readonly string[]): string | undefined {
  const raw = string(value);
  if (!raw) return undefined;
  try {
    const url = new URL(raw);
    if (url.protocol !== "https:" || !allowedHosts.includes(url.hostname) || url.username || url.password) return undefined;
    return url.toString();
  } catch {
    return undefined;
  }
}

function licenseValue(value: unknown): { identifier?: string; url?: string } | undefined {
  const url = string(value);
  if (!url) return undefined;
  if (url === RIGHTS_CC0 || url === "https://creativecommons.org/publicdomain/zero/1.0/") return { identifier: "CC0", url };
  if (url === RIGHTS_PDM || url === "https://creativecommons.org/publicdomain/mark/1.0/") return { identifier: "PDM", url };
  const creativeCommons = /^https?:\/\/creativecommons\.org\/licenses\/(by(?:-sa)?)\/\d\.\d\/?$/u.exec(url);
  if (creativeCommons) return { identifier: `CC ${creativeCommons[1]!.toUpperCase()}`, url: url.replace(/^http:/u, "https:") };
  return { url };
}

function explicitClosed(value: unknown): boolean {
  const text = string(value)?.toLowerCase();
  if (!text) return false;
  return /(?:all rights reserved|in copyright|no reuse|not for reuse|no redistribution|no-distribute|restricted|permission required|copyright protected)/u.test(text);
}

function withinDeviceLimits(width: unknown, height: unknown, maxDimension = 1600): boolean {
  const number = (value: unknown) => typeof value === "number" ? value : typeof value === "string" ? Number(value) : NaN;
  const w = number(width), h = number(height);
  return (!Number.isFinite(w) || (w >= 64 && w <= maxDimension))
    && (!Number.isFinite(h) || (h >= 64 && h <= maxDimension));
}

function json(fetcher: typeof fetch, url: URL, headers?: HeadersInit): Promise<unknown> {
  return requestJson(url.href, {
    method: "GET",
    headers: { Accept: "application/json", ...Object.fromEntries(new Headers(headers).entries()) },
    redirect: "manual",
  }, fetcher, 512_000, 8_000);
}

function queryText(query: GalleryQuery, fallback: string): string {
  const value = query.search?.trim() || query.author?.trim() || fallback;
  return value.slice(0, 120);
}

function getYearFilter(query: GalleryQuery, start?: number, end?: number): boolean {
  return (query.dateFrom === undefined || end === undefined || end >= query.dateFrom)
    && (query.dateTo === undefined || start === undefined || start <= query.dateTo);
}

// Fine Art is a visual-art theme, so matching the word "painting" in a title or
// description is insufficient. Keep this deliberately based on each museum's
// controlled object/work type rather than free-text metadata.
function fineArtType(value: unknown): boolean {
  const type = string(value)?.toLowerCase().replace(/[._-]+/gu, " ").trim();
  if (!type) return false;
  return /\b(?:paintings?|drawings?|prints?|sculptures?|watercolou?rs?|etchings?|lithographs?|engravings?|woodcuts?|reliefs?)\b/u.test(type);
}

function metFineArtObject(object: JsonObject): boolean {
  const objectName = string(object.objectName);
  const classification = string(object.classification);
  const medium = string(object.medium);
  const kind = objectName?.toLowerCase() ?? "";
  const classText = classification?.toLowerCase() ?? "";
  const mediumText = medium?.toLowerCase() ?? "";
  // The API's objectName describes physical object type. Require a supported
  // type and reject facsimiles/reproductions even when their title says painting.
  if (/\b(?:facsimile|reproduction|replica|ceramic|porcelain|pottery)\b/u.test(`${kind} ${classText} ${mediumText}`)) return false;
  return fineArtType(objectName)
    || /\b(?:paintings?|drawings?|prints?|sculpture|etchings?|lithographs?|engravings?|woodcuts?)\b/u.test(kind)
    || /\b(?:paintings?|drawings?|prints?|sculpture|etchings?|lithographs?|engravings?|woodcuts?)\b/u.test(classText);
}

function EuropeanaProvider(apiKey: string): GalleryProvider {
  const imageHosts = ["api.europeana.eu"] as const;
  return {
    id: "europeana",
    imageHosts,
    async search(query, fetcher) {
      const url = new URL(EUROPEANA_SEARCH);
      const themeTerm: Record<GalleryTheme, string> = {
        "fine-art": "painting",
        "time-travel": "historical photograph",
        "historical-atlas": "historic map",
        "natural-history": "botanical illustration",
        "vintage-design": "poster",
        "japanese-heritage": "Japanese art",
      };
      url.searchParams.set("query", queryText(query, themeTerm[query.theme]));
      url.searchParams.set("reusability", "open");
      url.searchParams.set("media", "true");
      url.searchParams.set("thumbnail", "true");
      url.searchParams.set("rows", String(positiveInt(query.limit, 5, 10)));
      url.searchParams.set("start", String((positiveInt(query.page, 1, 100) - 1) * positiveInt(query.limit, 5, 10) + 1));
      url.searchParams.set("profile", "standard");
      const root = record(await json(fetcher, url, { "X-Api-Key": apiKey }));
      const items = Array.isArray(root?.items) ? root.items : [];
      const result: GalleryCandidate[] = [];
      for (const value of items) {
        const item = record(value);
        if (!item) continue;
        const rightsRaw = strings(item.rights)[0];
        if (item.previewNoDistribute === true || explicitClosed(rightsRaw)) continue;
        // edmPreview is the Europeana-generated thumbnail covered by the record's edm:rights.
        // edmIsShownBy is a provider URL and is intentionally not fetched by this adapter.
        const imageUrl = safeImageUrl(strings(item.edmPreview)[0], imageHosts);
        const providerId = string(item.id)?.replace(/^\//, "");
        const title = strings(item.title)[0];
        if (!imageUrl || !providerId || !title) continue;
        const creators = strings(item.dcCreator);
        const date = strings(item.year)[0] ?? strings(item.edmTimespanLabel)[0];
        const range = years(date);
        if (!getYearFilter(query, range.start, range.end)) continue;
        const sourcePath = providerId.split("/").map((part) => encodeURIComponent(part)).join("/");
        const sourceUrl = `https://www.europeana.eu/item/${sourcePath}`;
        result.push({
          provider: "europeana", providerId, title, creator: creators[0], creationDate: date,
          creationDateStart: range.start, creationDateEnd: range.end, category: query.theme,
          institution: strings(item.dataProvider)[0], country: strings(item.country)[0],
          tags: strings(item.dcSubject).slice(0, 12), image: { url: imageUrl },
          rights: { ...licenseValue(rightsRaw), attribution: strings(item.dataProvider)[0] },
          metadataRights: "CC0 1.0 (Europeana metadata)", sourceUrl,
        });
      }
      return result;
    },
  };
}

const AIC_THEME_TERMS: Record<GalleryTheme, string> = {
  "fine-art": "painting",
  "time-travel": "photograph",
  "historical-atlas": "map",
  "natural-history": "botanical",
  "vintage-design": "poster",
  "japanese-heritage": "Japanese",
};

const articProvider: GalleryProvider = {
    id: "aic",
  imageHosts: ["www.artic.edu"],
  async search(query, fetcher) {
    const limit = positiveInt(query.limit, 5, 10);
    const url = new URL(AIC_SEARCH);
    url.searchParams.set("query[term][is_public_domain]", "true");
    url.searchParams.set("page", String(positiveInt(query.page, 1, 100)));
    url.searchParams.set("limit", String(limit));
    const term = queryText(query, AIC_THEME_TERMS[query.theme]);
    url.searchParams.set("q", term);
    url.searchParams.set("fields", "id,title,image_id,artist_title,date_display,place_of_origin,artwork_type_title,classification_title,classification_titles,department_title,is_public_domain,medium_display,dimensions,thumbnail");
    const root = record(await json(fetcher, url, {
      "User-Agent": "Pixovue Gallery (https://github.com/enjoydarts/pixovue)",
      "AIC-User-Agent": "Pixovue Gallery (https://github.com/enjoydarts/pixovue)",
    }));
    const data = Array.isArray(root?.data) ? root.data : [];
    // The API publishes the IIIF base in the response config. Keep the
    // historical URL as a fallback for fixtures and older API responses, but
    // do not assume that the CDN path can never change.
    const configuredIiif = string(record(root?.config)?.iiif_url);
    const iiifBase = configuredIiif && (() => {
      try {
        const parsed = new URL(configuredIiif);
        return parsed.protocol === "https:" && parsed.hostname === "www.artic.edu"
          ? parsed.href.replace(/\/$/u, "") : undefined;
      } catch { return undefined; }
    })();
    const result: GalleryCandidate[] = [];
    for (const value of data) {
      const item = record(value);
      const artworkClassifications = [...strings(item?.classification_title), ...strings(item?.classification_titles)];
      const publicDomain = item?.is_public_domain === true || item?.is_public_domain === 1 || item?.is_public_domain === "true";
      if (!item || !publicDomain
        || (query.theme === "fine-art" && !fineArtType(item.artwork_type_title) && !artworkClassifications.some(fineArtType))) continue;
      const imageId = string(item.image_id);
      const id = Number(item.id);
      const title = string(item.title);
      if (!imageId || !Number.isSafeInteger(id) || !title) continue;
      const date = string(item.date_display);
      const range = years(date);
      if (!getYearFilter(query, range.start, range.end)) continue;
      // The thumbnail metadata describes the source image, not its resized IIIF
      // rendition. Bound the requested width for tall images as well.
      const thumbnail = record(item.thumbnail);
      const sourceWidth = Number(thumbnail?.width), sourceHeight = Number(thumbnail?.height);
      const displayWidth = sourceWidth > 0 && sourceHeight > 0
        ? Math.max(1, Math.min(843, Math.floor(800 * sourceWidth / sourceHeight)))
        : 843;
      const imageUrl = safeImageUrl(`${iiifBase ?? "https://www.artic.edu/iiif/2"}/${encodeURIComponent(imageId)}/full/${displayWidth},/0/default.jpg`, this.imageHosts);
      if (!imageUrl) continue;
      result.push({
        provider: "aic", providerId: String(id), title, creator: string(item.artist_title),
        creationDate: date, creationDateStart: range.start, creationDateEnd: range.end,
        institution: "Art Institute of Chicago", country: string(item.place_of_origin), category: query.theme,
        tags: [item.artwork_type_title, item.classification_title, item.department_title,
          string(item.medium_display) ? `Medium: ${string(item.medium_display)}` : undefined,
          string(item.dimensions) ? `Dimensions: ${string(item.dimensions)}` : undefined]
          .map(string).filter((v): v is string => Boolean(v)),
        image: { url: imageUrl }, rights: { identifier: "PD", url: AIC_RIGHTS, attribution: "Art Institute of Chicago" },
        metadataRights: "CC0 1.0; description fields are CC BY 4.0 and omitted",
        sourceUrl: `https://www.artic.edu/artworks/${id}`,
      });
    }
    return result;
  },
};

const MET_THEME_TERMS: Record<GalleryTheme, string> = {
  "fine-art": "painting",
  "time-travel": "photograph",
  "historical-atlas": "map",
  "natural-history": "botanical illustration",
  "vintage-design": "poster",
  "japanese-heritage": "Japanese",
};

const metProvider: GalleryProvider = {
  id: "met",
  // Live API records have been observed redirecting the documented host to images2.
  imageHosts: ["images.metmuseum.org", "images2.metmuseum.org"],
  async search(query, fetcher) {
    const limit = positiveInt(query.limit, 5, 5);
    // The Met Search API has no public-domain search filter. Scan a bounded window and
    // confirm each candidate on its object record before accepting an image.
    const scanLimit = Math.min(25, limit * 5);
    const url = new URL(MET_SEARCH);
    url.searchParams.set("q", queryText(query, MET_THEME_TERMS[query.theme]));
    // "Painting" alone also matches the subject of objects in other departments.
    // Use European Paintings for the general Fine Art search and keep exhibition
    // queries broad so artist, date and topic constraints still apply.
    if (query.theme === "fine-art" && !query.search && !query.author
        && query.dateFrom === undefined && query.dateTo === undefined) {
      url.searchParams.set("departmentId", "11");
    }
    url.searchParams.set("hasImages", "true");
    url.searchParams.set("offset", String((positiveInt(query.page, 1, 100) - 1) * scanLimit));
    url.searchParams.set("limit", String(scanLimit));
    const root = record(await json(fetcher, url));
    const ids = Array.isArray(root?.objectIDs) ? root.objectIDs : [];
    const results: GalleryCandidate[] = [];
    // The Met's documented rate allowance is ample; keep object detail fan-out small and sequential.
    for (const rawId of ids.slice(0, scanLimit)) {
      if (typeof rawId !== "number" || !Number.isSafeInteger(rawId) || rawId < 1) continue;
      let object: JsonObject | undefined;
      try {
        object = record(await json(fetcher, new URL(String(rawId), MET_OBJECT)));
      } catch (error) {
        if (error instanceof SourceError && error.status === 429) throw error;
        continue;
      }
      if (!object || object.isPublicDomain !== true || (query.theme === "fine-art" && !metFineArtObject(object))) continue;
      const title = string(object.title);
      const imageUrl = safeImageUrl(object.primaryImageSmall || object.primaryImage, this.imageHosts);
      if (!title || !imageUrl) continue;
      const date = string(object.objectDate);
      const start = typeof object.objectBeginDate === "number" ? object.objectBeginDate : years(date).start;
      const end = typeof object.objectEndDate === "number" ? object.objectEndDate : years(date).end;
      if (!getYearFilter(query, start, end)) continue;
      const tags = Array.isArray(object.tags)
        ? object.tags.map((entry) => string(record(entry)?.term)).filter((v): v is string => Boolean(v)).slice(0, 12)
        : [];
      results.push({
        provider: "met", providerId: String(rawId), title, creator: string(object.artistDisplayName),
        creationDate: date, creationDateStart: start, creationDateEnd: end,
        institution: string(object.repository) ?? "The Metropolitan Museum of Art",
        country: string(object.country) || string(object.culture), category: query.theme,
        tags: [string(object.medium) ? `Medium: ${string(object.medium)}` : undefined,
          string(object.dimensions) ? `Dimensions: ${string(object.dimensions)}` : undefined, ...tags]
          .map(string).filter((value): value is string => Boolean(value)),
        image: { url: imageUrl }, rights: { identifier: "PD", url: MET_RIGHTS, attribution: "The Metropolitan Museum of Art" },
        metadataRights: "CC0 1.0 (The Met Open Access metadata)",
        sourceUrl: `https://www.metmuseum.org/art/collection/search/${rawId}`,
      });
      if (results.length >= limit) break;
    }
    return results;
  },
};

const CLEVELAND_THEME_TERMS: Record<GalleryTheme, string> = {
  "fine-art": "painting",
  "time-travel": "photograph",
  "historical-atlas": "map",
  "natural-history": "botanical",
  "vintage-design": "poster",
  "japanese-heritage": "Japanese",
};

const clevelandProvider: GalleryProvider = {
  id: "cleveland",
  imageHosts: ["openaccess-cdn.clevelandart.org"],
  async search(query, fetcher) {
    const limit = positiveInt(query.limit, 5, 10);
    const url = new URL("https://openaccess-api.clevelandart.org/api/artworks/");
    url.searchParams.set("cc0", "1");
    url.searchParams.set("has_image", "1");
    url.searchParams.set("skip", String((positiveInt(query.page, 1, 100) - 1) * limit));
    url.searchParams.set("limit", String(limit));
    url.searchParams.set("q", queryText(query, CLEVELAND_THEME_TERMS[query.theme]));
    const root = record(await json(fetcher, url));
    const rows = Array.isArray(root?.data) ? root.data : [];
    const results: GalleryCandidate[] = [];
    for (const value of rows) {
      const item = record(value);
      if (!item || item.share_license_status !== "CC0") continue;
      const images = record(item.images);
      const webImage = record(images?.web);
      const imageUrl = safeImageUrl(webImage?.url, this.imageHosts);
      if (webImage && !withinDeviceLimits(webImage.width, webImage.height)) continue;
      const id = Number(item.id);
      const title = string(item.title);
      if (!imageUrl || !Number.isSafeInteger(id) || !title) continue;
      const date = string(item.creation_date);
      const range = years(date);
      if (!getYearFilter(query, range.start, range.end)) continue;
      const creators = Array.isArray(item.creators) ? item.creators : [];
      const creator = creators.map(record).map((entry) => string(entry?.description)).find(Boolean);
      const accession = string(item.accession_number);
      const type = string(item.type);
      results.push({
        provider: "cleveland", providerId: String(id), title, creator,
        creationDate: date, creationDateStart: range.start, creationDateEnd: range.end,
        institution: "The Cleveland Museum of Art", country: string(item.culture),
        category: query.theme, description: string(item.description), tags: type ? [type] : [], image: { url: imageUrl },
        rights: { identifier: "CC0", url: RIGHTS_CC0, attribution: "The Cleveland Museum of Art" },
        metadataRights: "CC0 1.0 (Cleveland Museum of Art Open Access)",
        sourceUrl: accession
          ? `https://www.clevelandart.org/art/${encodeURIComponent(accession)}`
          : `https://www.clevelandart.org/art/${id}`,
      });
    }
    return results;
  },
};

const SMITHSONIAN_THEME_TERMS: Record<GalleryTheme, string> = {
  "fine-art": "painting",
  "time-travel": "historical photograph",
  "historical-atlas": "map",
  "natural-history": "botany",
  "vintage-design": "poster",
  "japanese-heritage": "Japanese art",
};

const RIJKSMUSEUM_THEME_TERMS: Record<GalleryTheme, string> = {
  "fine-art": "painting",
  "time-travel": "photograph",
  "historical-atlas": "map",
  "natural-history": "botanical",
  "vintage-design": "poster",
  "japanese-heritage": "print",
};
const RIJK_PDM = "https://creativecommons.org/publicdomain/mark/1.0/";

function rijksmuseumProvider(): GalleryProvider {
  const imageHosts = ["iiif.micr.io"] as const;
  const linkedArtUrl = (value: unknown): URL | undefined => {
    const raw = string(value);
    if (!raw) return undefined;
    try {
      const url = new URL(raw);
      const match = url.protocol === "https:" && ["id.rijksmuseum.nl", "data.rijksmuseum.nl"].includes(url.hostname)
        ? url.pathname.match(/^\/(\d{1,32})$/u)
        : null;
      if (!match || url.username || url.password) return undefined;
      return new URL(`https://data.rijksmuseum.nl/${match[1]}?_profile=la-framed`);
    } catch {
      return undefined;
    }
  };
  const imagePath = (value: unknown): string | undefined => {
    const raw = string(value);
    if (!raw) return undefined;
    try {
      const source = new URL(raw);
      if (source.protocol !== "https:" || source.hostname !== "iiif.micr.io" || source.username || source.password) return undefined;
      const match = source.pathname.match(/^\/([A-Za-z0-9_-]+)\/full\/max\/0\/default\.jpg$/u);
      return match ? `https://iiif.micr.io/${match[1]}/full/843,/0/default.jpg` : undefined;
    } catch {
      return undefined;
    }
  };
  const nameText = (value: unknown): string | undefined => {
    const name = record(value);
    if (name?.type !== "Name") return undefined;
    const content = string(name?.content);
    if (!content) return undefined;
    return content;
  };
  const cc0OrPdm = (value: unknown): "CC0" | "PDM" | undefined => {
    const text = string(value);
    if (text === RIGHTS_CC0 || text === "https://creativecommons.org/publicdomain/zero/1.0/") return "CC0";
    if (text === "http://creativecommons.org/publicdomain/mark/1.0/" || text === RIJK_PDM) return "PDM";
    return undefined;
  };
  const linkedArtRights = (value: unknown): Array<"CC0" | "PDM"> => {
    const right = record(value);
    if (!right) return [];
    const values: unknown[] = [right.id];
    for (const kind of Array.isArray(right.classified_as) ? right.classified_as : []) values.push(record(kind)?.id);
    for (const name of Array.isArray(right.identified_by) ? right.identified_by : []) {
      const identifier = record(name);
      values.push(identifier?.id, identifier?.content);
    }
    for (const note of Array.isArray(right.referred_to_by) ? right.referred_to_by : []) values.push(record(note)?.content);
    return values.map(cc0OrPdm).filter((license): license is "CC0" | "PDM" => Boolean(license));
  };
  return {
    id: "rijksmuseum",
    imageHosts,
    async search(query, fetcher) {
      // A page traversal costs one request per page. The worker gives this
      // provider six discovery requests total, while resolving one result can
      // cost three more (object -> visual item -> digital object). Keep the
      // combined worst case within that budget instead of throwing after the
      // search and discarding every candidate.
      const position = positiveInt(query.page, 1, 100) - 1;
      const page = 1 + position % 3;
      let remaining = 6;
      const bounded: typeof fetch = async (input, init) => {
        if (remaining <= 0) throw new Error("Discovery limit");
        remaining--;
        return fetcher(input, init);
      };
      const scanLimit = Math.min(25, positiveInt(query.limit, 5, 5) * 5);
      const searchUrl = new URL("https://data.rijksmuseum.nl/search/collection");
      searchUrl.searchParams.set("imageAvailable", "true");
      searchUrl.searchParams.set("type", RIJKSMUSEUM_THEME_TERMS[query.theme]);
      if (query.author?.trim()) searchUrl.searchParams.set("creator", query.author.trim().slice(0, 120));
      if (query.search?.trim()) searchUrl.searchParams.set("description", query.search.trim().slice(0, 120));
      let current = searchUrl;
      let pageItems: unknown[] = [];
      for (let index = 1; index <= page; index++) {
        const root = record(await json(bounded, current));
        pageItems = Array.isArray(root?.orderedItems) ? root.orderedItems : [];
        if (index === page) break;
        const next = record(root?.next);
        const nextUrl = string(next?.id);
        if (!nextUrl) return [];
        let parsed: URL;
        try { parsed = new URL(nextUrl); } catch { return []; }
        if (parsed.protocol !== "https:" || parsed.hostname !== "data.rijksmuseum.nl" || parsed.pathname !== "/search/collection") return [];
        current = parsed;
      }
      const results: GalleryCandidate[] = [];
      let checked = 0;
      // Walk a different object on each visit to the same page.
      const start = Math.floor(position / 3) % Math.max(1, pageItems.length);
      for (const candidate of pageItems.slice(start).concat(pageItems.slice(0,start))) {
        if (remaining < 1 || results.length > 0 && remaining < 3) break;
        if (checked >= scanLimit) break;
        const pid = string(record(candidate)?.id);
        const match = pid?.match(/^https:\/\/id\.rijksmuseum\.nl\/(\d{1,20})$/u);
        if (!match) continue;
        checked++;
        const object = record(await json(bounded, new URL(`https://data.rijksmuseum.nl/${match[1]}?_profile=la-framed`), { Accept: "application/ld+json" }));
        if (object?.type !== "HumanMadeObject") continue;
        const subjectOf = Array.isArray(object.subject_of) ? object.subject_of : [];

        // Rijksmuseum's current IIIF tutorial documents the image chain as
        // HumanMadeObject.shows -> VisualItem.digitally_shown_by -> DigitalObject.access_point.
        // Rights are read from the VisualItem (or its linked DigitalObject), never inferred
        // from a search result or an unrelated image on the object record.
        let selectedImage: string | undefined;
        let imageRights: "CC0" | "PDM" | undefined;
        const shown = Array.isArray(object.shows) ? object.shows : [];
        // Resolve only one linked visual item and one digital object. The
        // discovery wrapper allows six requests for this provider; traversing
        // every alternate representation can otherwise exhaust that budget
        // and turn an otherwise usable partial result into a provider failure.
        for (const shownValue of shown.slice(0, 1)) {
          const visualUrl = linkedArtUrl(record(shownValue)?.id);
          if (!visualUrl || !remaining) continue;
          let visual: JsonObject | undefined;
          try { visual = record(await json(bounded, visualUrl, { Accept: "application/ld+json" })); }
          catch (error) {
            if (error instanceof SourceError && error.status === 429) throw error;
            continue;
          }
          if (visual?.type !== "VisualItem") continue;
          const visualRights = (Array.isArray(visual.subject_to) ? visual.subject_to : [])
            .flatMap((right) => linkedArtRights(right))
            .find((license): license is "CC0" | "PDM" => Boolean(license));
          const shownBy = Array.isArray(visual.digitally_shown_by) ? visual.digitally_shown_by : [];
          for (const digitalValue of shownBy.slice(0, 1)) {
            const digitalUrl = linkedArtUrl(record(digitalValue)?.id);
            if (!digitalUrl || !remaining) continue;
            let digital: JsonObject | undefined;
            try { digital = record(await json(bounded, digitalUrl, { Accept: "application/ld+json" })); }
            catch (error) {
              if (error instanceof SourceError && error.status === 429) throw error;
              continue;
            }
            if (digital?.type !== "DigitalObject") continue;
            const accessPoints = Array.isArray(digital.access_point) ? digital.access_point : [];
            const image = imagePath(record(accessPoints[0])?.id);
            const digitalRights = (Array.isArray(digital.subject_to) ? digital.subject_to : [])
              .flatMap((right) => linkedArtRights(right))
              .find((license): license is "CC0" | "PDM" => Boolean(license));
            const license = visualRights ?? digitalRights;
            if (image && license) {
              selectedImage = image;
              imageRights = license;
              break;
            }
          }
          if (selectedImage) break;
        }

        // Preserve the older embedded Linked Art shape when the exact digital object
        // and its rights are embedded directly in the HumanMadeObject record.
        if (!selectedImage || !imageRights) {
          for (const subject of subjectOf) {
            const carriers = Array.isArray(record(subject)?.digitally_carried_by) ? record(subject)!.digitally_carried_by as unknown[] : [];
            for (const carrierValue of carriers) {
              const carrier = record(carrierValue);
              const accessPoints = Array.isArray(carrier?.access_point) ? carrier.access_point : [];
              const image = imagePath(record(accessPoints[0])?.id);
              if (!image) continue;
              const rightsRows = Array.isArray(carrier?.referred_to_by) ? carrier.referred_to_by : [];
              for (const rightRow of rightsRows) {
                const license = cc0OrPdm(record(rightRow)?.content);
                if (license) { selectedImage = image; imageRights = license; break; }
              }
              if (selectedImage) break;
            }
            if (selectedImage) break;
          }
        }
        if (!selectedImage || !imageRights) continue;
        // Rijksmuseum's board-approved 2024 Information & Data Policy states that it does not
        // claim copyright on associated object metadata (section 1.1), provides eligible
        // information/data as PDM or CC0 (section 3.7.1–3.7.2), and withholds third-party data
        // without reuse permission (section 3.7.4):
        // https://data.rijksmuseum.nl/assets/files/RMA_InformationDataPolicy_ENG_v1.1_def-4cc333d4f8d60978a500348bf39887e6.pdf
        // Descriptive creative text is omitted; image rights are still checked above per image.
        const identifiedBy = Array.isArray(object.identified_by) ? object.identified_by : [];
        const title = identifiedBy.map(nameText).find((value) => Boolean(value));
        const production = record(object.produced_by);
        const parts = Array.isArray(production?.part) ? production.part : [];
        const maker = parts.map(record).flatMap((part) => Array.isArray(part?.carried_out_by) ? part.carried_out_by.map(record) : [])
          .flatMap((person) => Array.isArray(person?.notation) ? person.notation.map(record) : [])
          .map((notation) => string(record(notation)?.["@value"]))
          .find(Boolean);
        const timespan = record(production?.timespan);
        const date = Array.isArray(timespan?.identified_by)
          ? timespan.identified_by.map(nameText).find((value) => Boolean(value))
          : undefined;
        const range = years(date);
        if (!title || !getYearFilter(query, range.start, range.end)) continue;
        const providerId = match[1];
        const classifications = Array.isArray(object.classified_as) ? object.classified_as : [];
        const tags = classifications.flatMap((classification) => Array.isArray(record(classification)?.notation)
          ? (record(classification)!.notation as unknown[]).map(record).map((notation) => string(notation?.["@value"]))
          : []).filter((value): value is string => Boolean(value));
        results.push({
          provider: "rijksmuseum", providerId, title, creator: maker, creationDate: date,
          creationDateStart: range.start, creationDateEnd: range.end,
          institution: "Rijksmuseum", country: "Netherlands", category: query.theme, tags,
          image: { url: selectedImage },
          rights: { identifier: imageRights, url: imageRights === "CC0" ? RIGHTS_CC0 : RIJK_PDM, attribution: "Rijksmuseum" },
          metadataRights: "Rijksmuseum Information & Data Policy (associated object metadata)",
          sourceUrl: `https://id.rijksmuseum.nl/${providerId}`,
        });
        if (results.length >= positiveInt(query.limit, 5, 5)) break;
      }
      return results;
    },
  };
}

function smithsonianProvider(apiKey: string): GalleryProvider {
  const imageHosts = ["ids.si.edu"] as const;
  return {
    id: "smithsonian",
    imageHosts,
    async search(query, fetcher) {
      const limit = positiveInt(query.limit, 5, 10);
      const url = new URL("https://api.si.edu/openaccess/api/v1.0/search");
      const themeQuery = queryText(query, SMITHSONIAN_THEME_TERMS[query.theme]);
      url.searchParams.set("q", `online_media_type:Images AND (${themeQuery})`);
      url.searchParams.set("type", "edanmdm");
      // Some Smithsonian records match a theme but have no image, and compact
      // search rows do not expose media. Oversample a small, bounded page so
      // the device can still get a few usable works without broad crawling.
      const searchRows = Math.min(limit * 4, 40);
      url.searchParams.set("rows", String(searchRows));
      url.searchParams.set("start", String((positiveInt(query.page, 1, 100) - 1) * searchRows));
      // The API key is required by the Smithsonian's api.data.gov endpoint. Do not log the URL.
      url.searchParams.set("api_key", apiKey);
      const root = record(await json(fetcher, url));
      const response = record(root?.response);
      const rows = Array.isArray(response?.rows) ? response.rows.slice(0, searchRows) : [];
      async function* fullRows(): AsyncGenerator<{ row: JsonObject; content: JsonObject; descriptive: JsonObject }> {
        for (let offset = 0; offset < rows.length; offset += 3) {
          const batch = await Promise.all(rows.slice(offset, offset + 3).map(async (value) => {
            const row = record(value);
            let content = record(row?.content);
            let descriptive = record(content?.descriptiveNonRepeating);
            if (!row || !descriptive) return undefined;
            // Smithsonian search results are intentionally compact and commonly omit
            // online_media and freetext. The content endpoint returns the full record.
            if (!record(descriptive.online_media)?.media) {
              const id = string(row.id);
              if (!id || id.length > 240) return undefined;
              const detailUrl = new URL(`https://api.si.edu/openaccess/api/v1.0/content/${encodeURIComponent(id)}`);
              detailUrl.searchParams.set("api_key", apiKey);
              try {
                const detailRoot = record(await json(fetcher, detailUrl));
                const detailResponse = record(detailRoot?.response);
                const detailContent = record(detailResponse?.content);
                const detailDescriptive = record(detailContent?.descriptiveNonRepeating);
                if (detailContent && detailDescriptive) {
                  content = detailContent;
                  descriptive = detailDescriptive;
                }
              } catch (error) {
                // A single stale/unavailable record should not empty the provider.
                // Keep rate limiting visible so the caller can back off.
                if (error instanceof SourceError && error.status === 429) throw error;
                return undefined;
              }
            }
            return { row, content: content ?? {}, descriptive };
          }));
          for (const entry of batch) if (entry) yield entry;
        }
      }
      const results: GalleryCandidate[] = [];
      for await (const { row, content, descriptive } of fullRows()) {
        const metadataAccess = string(record(descriptive.metadata_usage)?.access);
        const online = record(descriptive.online_media);
        const media = Array.isArray(online?.media) ? online.media : [];
        const mediaItem = media.map(record).find((entry) => {
          if (entry?.type !== "Images") return false;
          const access = string(record(entry.usage)?.access);
          return !access || access === "CC0" || access === "PDM" || access === "PD";
        });
        if (!mediaItem) continue;
        const mediaAccess = string(record(mediaItem.usage)?.access);
        const originalImage = safeImageUrl(mediaItem.content, imageHosts);
        if (!originalImage) continue;
        const rendition = new URL(originalImage);
        if (rendition.pathname !== '/ids/deliveryService') continue;
        const mediaId = rendition.searchParams.get('id');
        if (!mediaId || !/^(?:ark:\/)?[A-Za-z0-9._\/-]{1,160}$/u.test(mediaId)) continue;
        const imageUrl = new URL(rendition.origin + '/ids/deliveryService');
        imageUrl.searchParams.set('id', mediaId);
        imageUrl.searchParams.set('max', '780');
        const id = string(row.id);
        const title = string(row.title);
        if (!imageUrl || !id || !title) continue;
        const freetext = Array.isArray(content?.freetext) ? content.freetext : [];
        const findText = (labels: string[]): string | undefined => {
          for (const value of freetext) {
            const field = record(value);
            const label = string(field?.label)?.toLowerCase();
            const text = string(field?.content);
            if (label && text && labels.includes(label)) return text;
          }
          return undefined;
        };
        const date = findText(["date", "date made", "date created"]);
        const range = years(date);
        if (!getYearFilter(query, range.start, range.end)) continue;
        const providerId = id.slice(0, 160);
        const unit = string(row.unitCode) ?? string(descriptive.unit_code);
        const institution = string(descriptive.data_source) ?? (unit ? `Smithsonian (${unit})` : "Smithsonian Institution");
        results.push({
          provider: "smithsonian", providerId, title,
          creator: findText(["name", "maker", "artist"]),
          creationDate: date, creationDateStart: range.start, creationDateEnd: range.end,
          institution, category: query.theme,
          tags: [findText(["object type"]), findText(["topic"])].filter((v): v is string => Boolean(v)),
          image: { url: imageUrl.href },
          rights: mediaAccess === "CC0" ? { identifier: "CC0", url: RIGHTS_CC0, attribution: institution } : undefined,
          metadataRights: metadataAccess === "CC0" ? "CC0 1.0 (Smithsonian Open Access)" : undefined,
          sourceUrl: `https://collections.si.edu/search/detail/${encodeURIComponent(providerId)}`,
        });
        if (results.length >= limit) break;
      }
      return results;
    },
  };
}

export function galleryProviders(env: {
  GALLERY_EUROPEANA_API_KEY?: string;
  GALLERY_SMITHSONIAN_API_KEY?: string;
  PIXOVUE_GALLERY_NDL_ENABLED?: string;
}): GalleryProvider[] {
  const providers: GalleryProvider[] = [articProvider, metProvider, clevelandProvider, rijksmuseumProvider()];
  const europeanaKey = env.GALLERY_EUROPEANA_API_KEY?.trim();
  if (europeanaKey) providers.push(EuropeanaProvider(europeanaKey));
  const smithsonianKey = env.GALLERY_SMITHSONIAN_API_KEY?.trim();
  if (smithsonianKey) providers.push(smithsonianProvider(smithsonianKey));
  providers.push(japanSearchProvider());
  if (env.PIXOVUE_GALLERY_NDL_ENABLED === "true") providers.push(ndlProvider());
  return providers;
}
