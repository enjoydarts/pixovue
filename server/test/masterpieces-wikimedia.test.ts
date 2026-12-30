import test from "node:test";
import assert from "node:assert/strict";
import {
  WikimediaBackoffError,
  VERIFIED_MASTERPIECE_SEEDS,
  classifyWikimediaRights,
  discoverMasterpieceQids,
  fetchMasterpieceWikimedia,
  isSafeMasterpieceThumbnailUrl,
  readMasterpieceWikimedia,
  readMasterpieceThumbnailVariant,
  scoreWikimediaCandidates,
  verifyMasterpieceThumbnail,
} from "../src/gallery/masterpieces-wikimedia.ts";
import { isApprovedWikimediaThumbnail } from "../src/gallery/masterpieces-registry.ts";

const json = (value: unknown, status = 200, headers: HeadersInit = {}) => new Response(JSON.stringify(value), {
  status, headers: { "Content-Type": "application/json", ...Object.fromEntries(new Headers(headers).entries()) },
});
const qid = "Q12418";
const creator = "Q762";
const file = "Mona Lisa.jpg";
function thumbUrl(title: string, width: number) {
  const name = encodeURIComponent(title.replace(/^File:/u, "").replace(/ /gu, "_"));
  return 'https://upload.wikimedia.org/wikipedia/commons/thumb/a/a1/' + name + '/' + width + 'px-' + name;
}
const thumb330 = thumbUrl(file, 330);
const thumb500 = "https://upload.wikimedia.org/wikipedia/commons/thumb/a/a1/Mona_Lisa.jpg/500px-Mona_Lisa.jpg";

function statement(value: unknown, rank = "normal", qualifiers?: Record<string, unknown>) {
  return { rank, mainsnak: { snaktype: "value", datavalue: value }, qualifiers };
}
function snak(value: unknown) { return { snaktype: "value", datavalue: value }; }
function entity() {
  return {
    labels: { en: { value: "Mona Lisa" }, ja: { value: "モナ・リザ" } },
    sitelinks: { enwiki: { title: "Mona Lisa" }, jawiki: { title: "モナ・リザ" }, commonswiki: { title: "Mona Lisa" } },
    claims: {
      P18: [statement({ value: file, type: "string" }, "preferred"), statement({ value: "Ignored.jpg", type: "string" })],
      P170: [statement({ value: { id: creator }, type: "wikibase-entityid" })],
      P195: [statement({ value: { id: "Q185372" }, type: "wikibase-entityid" }, "normal", { P217: [snak({ value: "INV-42", type: "string" })] })],
      P571: [statement({ value: { time: "+1503-00-00T00:00:00Z", precision: 9, before: 0, after: 0,
        calendarmodel: "http://www.wikidata.org/entity/Q1985727" }, type: "time" })],
      P31: [statement({ value: { id: "Q3305213" }, type: "wikibase-entityid" })],
      P217: [statement({ value: "INV-42", type: "string" }, "normal", { P195: [snak({ value: { id: "Q185372" }, type: "wikibase-entityid" })] })],
    },
  };
}
function pageviews(views: number) { return { items: [{ timestamp: "20261101", views }] }; }
function commonsPage(title: string, width: number, height: number, thumbnailUrl?: string) {
  const thumb = thumbnailUrl ?? thumbUrl(title, width);
  return { pageid: 77, title, imageinfo: [{ url: "https://upload.wikimedia.org/wikipedia/commons/a/a1/Mona_Lisa.jpg",
    thumburl: thumb, thumbwidth: width, thumbheight: height, width: 7479, height: 11146, mime: "image/jpeg",
    sha1: "0123456789abcdef0123456789abcdef01234567", timestamp: "2026-12-20T12:00:00Z",
    extmetadata: {
      LicenseShortName: { value: "Public domain" }, UsageTerms: { value: "Public domain" }, Copyrighted: { value: "false" },
      AttributionRequired: { value: "false" }, Restrictions: { value: "" }, Artist: { value: "Leonardo da Vinci" },
      Credit: { value: "C2RMF" },
    } }] };
}

function fixtureFetcher(options: { jawikiStatus?: number; apiError?: unknown; thumbnailUrl?: string;
  tall?: boolean; mutate330?: (page: ReturnType<typeof commonsPage>) => void } = {}) {
  const urls: URL[] = [];
  const fetcher: typeof fetch = async (input, init) => {
    const url = new URL(String(input));
    urls.push(url);
    assert.equal(new Headers(init?.headers).get("User-Agent"), "Pixovue/2.16.9 (+https://github.com/enjoydarts/pixovue)");
    if (url.hostname === "www.wikidata.org") {
      if (options.apiError) return json({ error: options.apiError });
      const ids = (url.searchParams.get("ids") ?? "").split("|");
      return json({ entities: Object.fromEntries(ids.map((id) => [id, id === qid ? entity() : {
        labels: { en: { value: "Leonardo da Vinci" }, ja: { value: "レオナルド・ダ・ヴィンチ" } },
        claims: { P570: [statement({ value: { time: "+1519-05-02T00:00:00Z", precision: 11, before: 0, after: 0 }, type: "time" })] },
      }])) });
    }
    if (url.hostname === "commons.wikimedia.org") {
      if (url.searchParams.get("prop") === "imageinfo") {
        const width = Number(url.searchParams.get("iiurlwidth"));
        const title = url.searchParams.get("titles")?.split("|")[0] ?? `File:${file}`;
        const height = width === 330 ? 564 : width === 500 ? (options.tall ? 855 : 745) : 1431;
        const page = commonsPage(title, width, height, width === 500 ? options.thumbnailUrl : undefined);
        if (width === 330) options.mutate330?.(page);
        return json({ query: { pages: [page] } });
      }
      if (url.searchParams.get("prop") === "revisions") {
        return json({ query: { pages: [{ pageid: 77, revisions: [{ revid: 1259378186, timestamp: "2026-12-20T13:00:00Z",
          slots: { main: { content: "{{PD-art|PD-old-100-expired}}\n{{PD-retouched-user|Example}}" } } }] }] } });
      }
    }
    if (url.hostname === "wikimedia.org") {
      if (url.pathname.includes("/ja.wikipedia.org/")) return json({}, options.jawikiStatus ?? 404);
      return json(pageviews(126196));
    }
    throw new Error(`unexpected URL ${url.href}`);
  };
  return { fetcher, urls };
}

test("checked-in verified seed set contains the eight supplied QIDs", () => {
  assert.deepEqual(VERIFIED_MASTERPIECE_SEEDS.map((seed) => seed.qid),
    ["Q12418", "Q151047", "Q328523", "Q219831", "Q45585", "Q698487", "Q185372", "Q252485"]);
});

test("metadata adapter preserves claims/revision/hash, selects fitting 500px thumbnail and leaves PD for manual review", async () => {
  const fixture = fixtureFetcher();
  const [work] = await fetchMasterpieceWikimedia([qid], { fetcher: fixture.fetcher, minIntervalMs: 0,
    now: new Date("2026-12-28T12:00:00Z") });
  assert.ok(work);
  assert.equal(work.titleEn, "Mona Lisa");
  assert.equal(work.titleJa, "モナ・リザ");
  assert.equal(work.imageFile, file);
  assert.equal(work.p18CurrentFile, file);
  assert.equal(work.claims.p18.length, 2);
  assert.equal(work.claims.p170[0]?.value.kind, "entity");
  assert.equal(work.claims.p195[0]?.qualifiers.P217?.[0]?.kind, "string");
  assert.equal(work.claims.p571[0]?.value.kind, "time");
  assert.equal(work.creatorLabels[0]?.death.length, 1);
  assert.equal(work.commonsPageId, 77);
  assert.equal(work.commonsRevisionId, 1259378186);
  assert.equal(work.commonsRevisionTimestamp, "2026-12-20T13:00:00Z");
  assert.equal(work.fileTimestamp, "2026-12-20T12:00:00Z");
  assert.equal(work.sha1, "0123456789abcdef0123456789abcdef01234567");
  assert.equal(work.sitelinks, 3, "all Wikidata project sitelinks are counted, not only EN and JA");
  assert.deepEqual(work.thumbnail, { url: thumb500, width: 500, height: 745, requestedWidth: 500 });
  assert.deepEqual(fixture.urls.flatMap(url => url.searchParams.get("iiurlwidth") ?? []), ["960", "500"]);
  assert.equal(work.rights.classification, "manual-review");
  assert.equal(work.rights.reviewed, false);
  assert.ok(work.rights.reasons.includes("public-domain-claim-needs-individual-review"));
  assert.equal(work.rights.licenseUrl, undefined, "never invent a license URL");
  assert.deepEqual(work.pageviews, { period: { from: "20261101", to: "20261130" }, en: 126196, ja: null });
  assert.equal(fixture.urls.filter((url) => url.hostname === "wikimedia.org").length, 2);
  assert.ok(fixture.urls.every((url) => url.searchParams.get("maxlag") === "5" || url.hostname === "wikimedia.org"));
});

test("tall paintings use 330px only after 500px exceeds the display height", async () => {
  const fixture = fixtureFetcher({ tall: true });
  const [work] = await fetchMasterpieceWikimedia([qid], { fetcher: fixture.fetcher, minIntervalMs: 0 });
  assert.deepEqual(work?.thumbnail, { url: thumb330, width: 330, height: 564, requestedWidth: 330 });
  assert.deepEqual(fixture.urls.flatMap(url => url.searchParams.get("iiurlwidth") ?? []), ["960", "500", "330"]);
  assert.equal(fixture.urls.length, 8);
  assert.equal(work?.sha1, "0123456789abcdef0123456789abcdef01234567");
});

test("330px fallback rejects mismatched Commons file versions or thumbnail basenames and widths", async () => {
  const changes: Array<(page: ReturnType<typeof commonsPage>) => void> = [
    page => { page.pageid = 78; },
    page => { page.imageinfo[0]!.sha1 = "b".repeat(40); },
    page => { page.imageinfo[0]!.timestamp = "2026-12-20T12:05:00Z"; },
    page => { page.imageinfo[0]!.thumburl = thumbUrl("Other.jpg", 330); },
    page => { page.imageinfo[0]!.thumburl = thumb500; },
  ];
  for (const mutate330 of changes) {
    const fixture = fixtureFetcher({ tall: true, mutate330 });
    const [work] = await fetchMasterpieceWikimedia([qid], { fetcher: fixture.fetcher, minIntervalMs: 0 });
    assert.equal(work?.thumbnail, null);
    assert.ok(work?.warnings.includes("no-fitting-330-500-or-960-thumbnail"));
  }
});

test("multi-page Commons revision query omits rvlimit and uses each page's latest revision", async () => {
  const ids = ["Q201", "Q202"];
  const files = new Map([["Q201", "First work.jpg"], ["Q202", "Second work.jpg"]]);
  const revisionRequests: URL[] = [];
  const fetcher: typeof fetch = async (input) => {
    const url = new URL(String(input));
    if (url.hostname === "www.wikidata.org") {
      const requested = (url.searchParams.get("ids") ?? "").split("|");
      return json({ entities: Object.fromEntries(requested.map((id) => [id, {
        labels: { en: { value: id }, ja: { value: id } },
        claims: { P18: [statement({ value: files.get(id), type: "string" }, "preferred")] },
      }])) });
    }
    if (url.hostname === "commons.wikimedia.org" && url.searchParams.get("prop") === "imageinfo") {
      const titles = (url.searchParams.get("titles") ?? "").split("|");
      return json({ query: { pages: titles.map((title, index) => ({
        pageid: 77 + index, title,
        imageinfo: [{ thumburl: thumb500, thumbwidth: 500, thumbheight: 745, width: 700, height: 1000,
          mime: "image/jpeg", sha1: "0123456789abcdef0123456789abcdef01234567", timestamp: "2026-12-20T12:00:00Z", extmetadata: {} }],
      })) } });
    }
    if (url.hostname === "commons.wikimedia.org" && url.searchParams.get("prop") === "revisions") {
      revisionRequests.push(url);
      return json({ query: { pages: [77, 78].map((pageid) => ({ pageid, revisions: [
        { revid: pageid + 1000, timestamp: "2026-12-29T12:00:00Z", slots: { main: { content: "{{PD-old-100}}" } } },
        { revid: pageid + 10, timestamp: "2020-01-01T00:00:00Z", slots: { main: { content: "{{No license}}" } } },
      ] })) } });
    }
    if (url.hostname === "wikimedia.org") return json({}, 404);
    throw new Error(`unexpected URL ${url.href}`);
  };

  const works = await fetchMasterpieceWikimedia(ids, { fetcher, minIntervalMs: 0, now: new Date("2026-12-30T12:00:00Z") });
  assert.equal(revisionRequests.length, 1);
  assert.equal(revisionRequests[0]?.searchParams.get("pageids"), "77|78");
  assert.equal(revisionRequests[0]?.searchParams.has("rvlimit"), false);
  assert.deepEqual(works.map((work) => work.commonsRevisionId), [1077, 1078]);
});

test("Commons's exact imageinfo tracking query is stripped, while unknown and duplicate query keys are rejected", async () => {
  const tracking = "?utm_source=commons.wikimedia.org&utm_campaign=imageinfo&utm_content=thumbnail";
  const accepted = fixtureFetcher({ thumbnailUrl: `${thumb500}${tracking}` });
  const [work] = await fetchMasterpieceWikimedia([qid], { fetcher: accepted.fetcher, minIntervalMs: 0 });
  assert.equal(work?.thumbnail?.url, thumb500, "persisted URL is canonical and queryless");
  assert.equal(isSafeMasterpieceThumbnailUrl(`${thumb500}${tracking}`), false, "the strict downstream guard remains queryless");

  const unknown = fixtureFetcher({ thumbnailUrl: `${thumb500}${tracking}&utm_medium=anything` });
  const [unknownWork] = await fetchMasterpieceWikimedia([qid], { fetcher: unknown.fetcher, minIntervalMs: 0 });
  assert.equal(unknownWork?.thumbnail, null);

  const duplicate = fixtureFetcher({ thumbnailUrl: `${thumb500}${tracking}&utm_source=commons.wikimedia.org` });
  const [duplicateWork] = await fetchMasterpieceWikimedia([qid], { fetcher: duplicate.fetcher, minIntervalMs: 0 });
  assert.equal(duplicateWork?.thumbnail, null);
});

test("pinned file recheck reads that exact Commons file and exposes a P18 change", async () => {
  const fixture = fixtureFetcher();
  const pinned = await readMasterpieceWikimedia(qid, "Old Mona Lisa scan.jpg", { fetcher: fixture.fetcher, minIntervalMs: 0,
    now: new Date("2026-12-28T12:00:00Z") });
  assert.equal(pinned.imageFile, "Old Mona Lisa scan.jpg");
  assert.equal(pinned.p18CurrentFile, file);
  assert.ok(pinned.warnings.includes("p18-file-changed"));
  assert.ok(fixture.urls.some((url) => url.searchParams.get("titles")?.includes("Old_Mona_Lisa_scan.jpg")));
});

test("same-file thumbnail variant helper returns exact Commons version metadata and a fitting choice", async () => {
  const fixture = fixtureFetcher();
  const variant = await readMasterpieceThumbnailVariant(file, 500, { fetcher: fixture.fetcher, minIntervalMs: 0 });
  assert.deepEqual(variant, { thumbnail: { url: thumb500, width: 500, height: 745, requestedWidth: 500 },
    commonsPageId: 77, sha1: "0123456789abcdef0123456789abcdef01234567", fileTimestamp: "2026-12-20T12:00:00Z" });
});

test("a genuinely missing P18 is returned as a missing candidate; transport errors throw", async () => {
  const missing: typeof fetch = async (input) => {
    const url = new URL(String(input));
    if (url.hostname === "www.wikidata.org") return json({ entities: { [qid]: { labels: { en: { value: "No image" } }, claims: {} } } });
    throw new Error("unexpected follow-up");
  };
  const [candidate] = await fetchMasterpieceWikimedia([qid], { fetcher: missing, minIntervalMs: 0 });
  assert.equal(candidate?.imageFile, null);
  assert.ok(candidate?.warnings.includes("p18-image-missing"));
  await assert.rejects(fetchMasterpieceWikimedia([qid], { fetcher: async () => { throw new Error("offline"); }, minIntervalMs: 0 }), /offline/u);
});

test("rights classifier rejects restrictive, BY-SA and missing required attribution metadata", () => {
  const base = { LicenseShortName: { value: "Public domain" }, UsageTerms: { value: "Public domain" },
    Copyrighted: { value: "false" }, AttributionRequired: { value: "false" }, Restrictions: { value: "" } };
  assert.equal(classifyWikimediaRights(base, ["pd-art"]).classification, "manual-review");
  assert.equal(classifyWikimediaRights({ ...base, LicenseShortName: { value: "CC BY-SA 4.0" } }).classification, "reject");
  assert.equal(classifyWikimediaRights({ ...base, Restrictions: { value: "No reuse without permission" } }).classification, "reject");
  assert.equal(classifyWikimediaRights({ ...base, AttributionRequired: { value: "true" } }).classification, "reject");
  assert.equal(classifyWikimediaRights(undefined).classification, "manual-review");
});

test("429, 503, and maxlag stop the adapter and preserve Retry-After", async () => {
  for (const status of [429, 503]) {
    await assert.rejects(fetchMasterpieceWikimedia([qid], { minIntervalMs: 0,
      fetcher: async () => json({}, status, { "Retry-After": "17" }) }),
    (error: unknown) => error instanceof WikimediaBackoffError && error.status === status && error.retryAfter === 17);
  }
  await assert.rejects(fetchMasterpieceWikimedia([qid], { minIntervalMs: 0,
    fetcher: async () => json({ error: { code: "maxlag", info: "busy" } }, 200, { "Retry-After": "23" }) }),
  (error: unknown) => error instanceof WikimediaBackoffError && error.code === "maxlag" && error.retryAfter === 23);
});

test("Wikidata splits only oversized entity batches and keeps a bounded single-entity cap", async () => {
  const ids = ["Q1", "Q2", "Q3", "Q4", "Q5", "Q6", "Q7", "Q8"];
  const batchSizes: number[] = [];
  const splitFetcher: typeof fetch = async (input) => {
    const url = new URL(String(input));
    const batch = (url.searchParams.get("ids") ?? "").split("|");
    batchSizes.push(batch.length);
    const padding = "x".repeat(batch.length * 300_000);
    return json({ padding, entities: Object.fromEntries(batch.map((id) => [id, {
      labels: { en: { value: `Work ${id}` } }, claims: {},
    }])) });
  };
  const candidates = await fetchMasterpieceWikimedia(ids, { fetcher: splitFetcher, minIntervalMs: 0 });
  assert.deepEqual(batchSizes, [8, 4, 4]);
  assert.equal(candidates.length, ids.length);

  let singleCalls = 0;
  const tooLargeSingle: typeof fetch = async () => {
    singleCalls++;
    return json({ padding: "x".repeat(2_100_000), entities: { [qid]: { labels: {}, claims: {} } } });
  };
  await assert.rejects(fetchMasterpieceWikimedia([qid], { fetcher: tooLargeSingle, minIntervalMs: 0 }),
    /wikidata response too large/u);
  assert.equal(singleCalls, 1, "a single QID remains bounded and is not retried or split");
});

test("decompressed Content-Encoding bodies skip wire-length equality but retain declared and stream caps", async () => {
  const payload = JSON.stringify({ entities: { [qid]: { labels: { en: { value: "Mona Lisa" } }, claims: {} } } });
  const compressedFetcher: typeof fetch = async () => new Response(payload, { status: 200,
    headers: { "Content-Type": "application/json", "Content-Encoding": "gzip", "Content-Length": "4" } });
  const [decoded] = await fetchMasterpieceWikimedia([qid], { fetcher: compressedFetcher, minIntervalMs: 0 });
  assert.equal(decoded?.titleEn, "Mona Lisa");

  const identityFetcher: typeof fetch = async () => new Response(payload, { status: 200,
    headers: { "Content-Type": "application/json", "Content-Length": "4" } });
  await assert.rejects(fetchMasterpieceWikimedia([qid], { fetcher: identityFetcher, minIntervalMs: 0 }), /content length mismatch/u);

  const declaredOverCap: typeof fetch = async () => new Response("{}", { status: 200,
    headers: { "Content-Type": "application/json", "Content-Encoding": "gzip", "Content-Length": "2097153" } });
  await assert.rejects(fetchMasterpieceWikimedia([qid], { fetcher: declaredOverCap, minIntervalMs: 0 }), /response size rejected/u);

  const streamedOverCap = JSON.stringify({ entities: { [qid]: { labels: { en: { value: "x".repeat(2_100_000) } }, claims: {} } } });
  const streamFetcher: typeof fetch = async () => new Response(streamedOverCap, { status: 200,
    headers: { "Content-Type": "application/json" } });
  await assert.rejects(fetchMasterpieceWikimedia([qid], { fetcher: streamFetcher, minIntervalMs: 0 }), /response too large/u);
});

test("WDQS discovery requires operator artists and caps the query at 100", async () => {
  await assert.rejects(discoverMasterpieceQids([], { fetcher: async () => json({}), minIntervalMs: 0 }), /operator-provided/u);
  let queryText = "";
  const found = await discoverMasterpieceQids(["Q762"], { limit: 10_000, minIntervalMs: 0, fetcher: async (input) => {
    const url = new URL(String(input));
    queryText = url.searchParams.get("query") ?? "";
    return json({ results: { bindings: ["Q1", "Q2"].map((id, i) => ({ work: { value: `http://www.wikidata.org/entity/${id}` },
      links: { value: String(100 - i) } })) } });
  } });
  assert.equal(found.length, 2);
  assert.match(queryText, /VALUES \?artist \{ wd:Q762 \}/u);
  assert.match(queryText, /P18/u);
  assert.match(queryText, /LIMIT 100$/u);
  assert.doesNotMatch(queryText, /OFFSET/u);
});

test("Pageviews scoring uses log percentiles and carries missing-value coverage", () => {
  const scores = scoreWikimediaCandidates([
    { sitelinks: 10, pageviews: { period: { from: "20261101", to: "20261130" }, en: 0, ja: null } },
    { sitelinks: 30, pageviews: { period: { from: "20261101", to: "20261130" }, en: 100, ja: 25 } },
  ]);
  assert.equal(scores[0]?.percentiles.en, 0);
  assert.equal(scores[0]?.percentiles.ja, null);
  assert.equal(scores[0]?.coverage, 0.65);
  assert.equal(scores[1]?.coverage, 1);
  assert.ok((scores[1]?.score ?? 0) > (scores[0]?.score ?? 0));
  assert.equal(scoreWikimediaCandidates([{ sitelinks: null, pageviews: { period: { from: "", to: "" }, en: null, ja: null } }])[0]?.score, null);
});

test("thumbnail allowlist only accepts HTTPS Commons thumbnail paths and verifies bounded baseline JPEG", async () => {
  assert.equal(isSafeMasterpieceThumbnailUrl(thumb500), true);
  const hosts = ["upload.wikimedia.org", "thumb.wikimedia.org"];
  assert.equal(isSafeMasterpieceThumbnailUrl(thumb330), true);
  assert.equal(isApprovedWikimediaThumbnail(thumb330, hosts), true);
  assert.equal(isApprovedWikimediaThumbnail(thumb330, ["thumb.wikimedia.org"]), false);
  for (const url of [thumb330.replace("330px-", "400px-"), thumb330.replace("330px-Mona", "330px-Other"),
    thumb330.replace("upload.wikimedia.org", "commons.wikimedia.org")]) {
    assert.equal(isSafeMasterpieceThumbnailUrl(url), false);
    assert.equal(isApprovedWikimediaThumbnail(url, hosts), false);
  }
  assert.equal(isSafeMasterpieceThumbnailUrl("https://upload.wikimedia.org/wikipedia/commons/a/a1/Mona_Lisa.jpg"), false);
  assert.equal(isSafeMasterpieceThumbnailUrl("https://127.0.0.1/wikipedia/commons/thumb/a.jpg"), false);
  const bytes = Uint8Array.from([
    0xff, 0xd8, 0xff, 0xc0, 0, 17, 8, 2, 0xe9, 1, 0xf4, 3, 1, 17, 0, 2, 17, 1, 3, 17, 1,
    0xff, 0xda, 0, 8, 3, 1, 0, 2, 17, 3, 17, 0, 0, 0xff, 0xd9,
  ]);
  const result = await verifyMasterpieceThumbnail({ url: thumb500, width: 500, height: 745, requestedWidth: 500 },
    async () => new Response(bytes, { status: 200, headers: { "Content-Type": "image/jpeg", "Content-Length": String(bytes.length) } }), 0);
  assert.ok(result);
  assert.equal(result.width, 500);
  assert.equal(result.height, 745);
  const mismatchedBytes = Uint8Array.from([
    0xff, 0xd8, 0xff, 0xc0, 0, 17, 8, 2, 0xe8, 1, 0xf3, 3, 1, 17, 0, 2, 17, 1, 3, 17, 1,
    0xff, 0xda, 0, 8, 3, 1, 0, 2, 17, 3, 17, 0, 0, 0xff, 0xd9,
  ]);
  const verified = await verifyMasterpieceThumbnail({ url: thumb500, width: 500, height: 745, requestedWidth: 500 },
    async () => new Response(mismatchedBytes, { status: 200, headers: { "Content-Type": "image/jpeg", "Content-Length": String(mismatchedBytes.length) } }), 0);
  assert.equal(verified, null, "SOF dimensions intentionally differ from thumbnail metadata; reject the mismatch");
});
