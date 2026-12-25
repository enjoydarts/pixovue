import test from "node:test";
import assert from "node:assert/strict";
import { downloadGalleryImage } from "../src/gallery/assets.ts";
import { galleryFixture, galleryFixtureImage } from "../src/gallery/fixture.ts";
import { japanSearchProvider } from "../src/gallery/japan-search.ts";
import type { GalleryQuery } from "../src/gallery/model.ts";

const cc0Item = (overrides: Record<string, unknown> = {}) => ({
  id: "tfam_art_db-1232",
  common: {
    access: "PUBLIC",
    database: "tfam_art_db",
    contentsAccess: "internet",
    contentsRightsType: "cc0",
    contentsType: "image",
    contentsUrl: ["https://www.fujibi.or.jp/webp/assets/images/artwork/source/01232.jpg.webp"],
    thumbnailUrl: ["https://www.fujibi.or.jp/webp/assets/images/artwork/500x500/01232.jpg.webp"],
    title: "若い婦人の肖像",
    contributor: ["ニコラ・ド・ラルジリエール", "Nicolas de Largillière"],
    temporal: ["17世紀末-18世紀前半", "Late 17th-Early 18th c."],
    description: "肖像画についての公開解説。",
    subCategory: ["西洋美術", "日本美術"],
    linkUrl: "https://www.fujibi.or.jp/collection/artwork/01232/",
    ...overrides,
  },
});

const query: GalleryQuery = { theme: "fine-art", page: 1, limit: 4 };
const response = (items: unknown[]) => new Response(JSON.stringify({ list: items, hit: items.length, from: 1 }), {
  status: 200,
  headers: { "Content-Type": "application/json" },
});

test("Japan Search accepts a public CC0 TFAM record and maps the verified JPEG rendition", async () => {
  const provider = japanSearchProvider();
  let requestUrl: URL | undefined;
  const works = await provider.search(query, async (input) => {
    requestUrl = new URL(String(input));
    return response([cc0Item()]);
  });

  assert.equal(requestUrl?.origin, "https://jpsearch.go.jp");
  assert.equal(requestUrl?.pathname, "/api/item/search/tfam_art_db-default");
  assert.equal(requestUrl?.searchParams.get("size"), "4");
  assert.equal(requestUrl?.searchParams.get("from"), "1");
  assert.equal(requestUrl?.searchParams.get("keyword"), "絵画");
  assert.equal(works.length, 1);
  assert.equal(works[0]?.provider, "japan-search");
  assert.equal(works[0]?.providerId, "tfam_art_db-1232");
  assert.equal(works[0]?.titleJa, "若い婦人の肖像");
  assert.equal(works[0]?.creatorJa, "ニコラ・ド・ラルジリエール");
  assert.equal(works[0]?.creationDateStart, undefined, "non-Gregorian century labels are not guessed");
  assert.equal(works[0]?.image.url, "https://www.fujibi.or.jp/assets/images/artwork/500x500/01232.jpg");
  assert.deepEqual(works[0]?.rights, {
    identifier: "CC0",
    url: "https://creativecommons.org/publicdomain/zero/1.0/",
    attribution: "Tokyo Fuji Art Museum",
  });
});

test("Japan Search requests stay bounded and use caller query overrides", async () => {
  const provider = japanSearchProvider();
  let requestUrl: URL | undefined;
  const works = await provider.search({ ...query, page: 7, limit: 100, search: "Pissarro" }, async (input) => {
    requestUrl = new URL(String(input));
    return response([cc0Item()]);
  });
  assert.equal(requestUrl?.searchParams.get("size"), "8");
  assert.equal(requestUrl?.searchParams.get("from"), "49");
  assert.equal(requestUrl?.searchParams.get("keyword"), "Pissarro");
  assert.equal(works.length, 1);
});

test("Japan Search rejects records without matching public image rights and verified TFAM paths", async () => {
  const provider = japanSearchProvider();
  const closed = cc0Item({ contentsRightsType: "incr" });
  const privateItem = cc0Item({ access: "RESTRICTED" });
  const nonInternet = cc0Item({ contentsAccess: "restricted" });
  const wrongDatabase = cc0Item({ database: "other" });
  const wrongImageHost = cc0Item({
    contentsUrl: ["https://fujibi.or.jp.evil.example/webp/assets/images/artwork/source/01232.jpg.webp"],
  });
  const mismatchedThumbnail = cc0Item({
    thumbnailUrl: ["https://www.fujibi.or.jp/webp/assets/images/artwork/500x500/99999.jpg.webp"],
  });
  const mismatchedId = { ...cc0Item(), id: "tfam_art_db-99999" };
  const unsafeSource = cc0Item({ linkUrl: "https://www.fujibi.or.jp.evil.example/collection/artwork/01232/" });
  const works = await provider.search(query, async () => response([
    closed, privateItem, nonInternet, wrongDatabase, wrongImageHost, mismatchedThumbnail, mismatchedId, unsafeSource,
  ]));
  assert.deepEqual(works, []);
});

test("Japan Search validates optional year and author filters", async () => {
  const provider = japanSearchProvider();
  const work = cc0Item({ temporal: ["1890年"] });
  const works = await provider.search({ ...query, author: "unrelated", dateFrom: 1900 }, async () => response([work]));
  assert.deepEqual(works, []);
});

test("TFAM image retrieval follows the canonical museum host only", async () => {
  const provider=japanSearchProvider();
  const path="/assets/images/artwork/500x500/01232.jpg";
  const id=galleryFixture(new Date("2026-12-25T00:00:00Z")).payload!.artworks[0]!.image.id;
  const image=await downloadGalleryImage(`https://www.fujibi.or.jp${path}`,provider.imageHosts,async input=>{
    const url=new URL(String(input));
    if(url.hostname==="www.fujibi.or.jp")return new Response(null,{status:301,headers:{Location:`https://fujibi.or.jp${path}`}});
    assert.equal(url.href,`https://fujibi.or.jp${path}`);
    return galleryFixtureImage(id)!;
  });
  assert.equal(image?.width,400);
  assert.equal(await downloadGalleryImage(`https://www.fujibi.or.jp${path}`,provider.imageHosts,async()=>
    new Response(null,{status:301,headers:{Location:`https://fujibi.or.jp.evil.example${path}`}})),null);
});
