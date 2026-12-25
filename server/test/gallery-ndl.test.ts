import test from "node:test";
import assert from "node:assert/strict";
import { ndlProvider } from "../src/gallery/ndl.ts";
import type { GalleryQuery } from "../src/gallery/model.ts";

const query: GalleryQuery = { theme: "historical-atlas", page: 1, limit: 5 };
const manifest = (license: unknown, services: string[] = [
  "https://dl.ndl.go.jp/api/iiif/1879945/R0000001",
  "https://dl.ndl.go.jp/api/iiif/1879945/R0000002",
], accessRestrictions?: string) => ({
  "@context": "http://iiif.io/api/presentation/2/context.json",
  "@type": "sc:Manifest",
  label: "Synthetic NDL atlas",
  license,
  metadata: [
    { label: "Creator", value: "Synthetic maker" },
    ...(accessRestrictions ? [{ label: "Access Restrictions", value: accessRestrictions }] : []),
  ],
  sequences: [{ canvases: services.map((service, index) => ({
    "@id": `https://dl.ndl.go.jp/api/iiif/1879945/canvas/${index + 1}`,
    width: 5668,
    height: 3738,
    images: [{ resource: {
      "@id": `${service}/full/full/0/default.jpg`,
      service: { "@id": service, profile: "http://iiif.io/api/image/2/level2.json" },
    } }],
  })) }],
});
const jsonResponse = (body: unknown) => new Response(JSON.stringify(body), {
  status: 200,
  headers: { "Content-Type": "application/json" },
});

test("NDL accepts the real item-level Access Restrictions PDM field and requests a bounded IIIF image", async () => {
  const ndl = ndlProvider();
  let requestUrl = "";
  const works = await ndl.search(query, async (input) => {
    requestUrl = String(input);
    return jsonResponse(manifest("https://dl.ndl.go.jp/ja/help_iiif#api-%E3%81%AE%E5%88%A9%E7%94%A8%E3%81%AB%E3%81%A4%E3%81%84%E3%81%A6", undefined, "PDM"));
  });
  assert.equal(requestUrl, "https://dl.ndl.go.jp/api/iiif/1879945/manifest.json");
  assert.equal(works.length, 1);
  assert.equal(works[0]?.providerId, "1879945/R0000001");
  assert.equal(works[0]?.rights?.identifier, "PDM");
  assert.equal(works[0]?.image.url, "https://dl.ndl.go.jp/api/iiif/1879945/R0000001/full/960,/0/default.jpg");
  assert.match(works[0]?.description ?? "", /国立国会図書館デジタルコレクションのIIIF API/u);
  assert.equal(ndl.imageHosts.includes("dl.ndl.go.jp"), true);
});

test("NDL does not infer item permission from API terms or catalog visibility", async () => {
  const ndl = ndlProvider();
  const works = await ndl.search(query, async () => jsonResponse(manifest("https://dl.ndl.go.jp/ja/help_iiif#api-%E3%81%AE%E5%88%A9%E7%94%A8%E3%81%AB%E3%81%A4%E3%81%84%E3%81%A6")));
  assert.deepEqual(works, []);
});

test("NDL explicit item restrictions override any public-domain license value", async () => {
  const ndl = ndlProvider();
  const works = await ndl.search(query, async () => jsonResponse(manifest(
    "https://creativecommons.org/publicdomain/mark/1.0/", undefined, "In Copyright",
  )));
  assert.deepEqual(works, []);
});

test("NDL rejects redirects and hostile IIIF services", async () => {
  const ndl = ndlProvider();
  await assert.rejects(ndl.search(query, async () => new Response(null, {
    status: 302,
    headers: { Location: "https://attacker.example/manifest.json" },
  })));

  const hostile = await ndl.search(query, async () => jsonResponse(manifest(
    "https://creativecommons.org/publicdomain/mark/1.0/",
    ["https://evil.example/api/iiif/1879945/R0000001"],
  )));
  assert.deepEqual(hostile, []);
});

test("NDL rotates through reviewed canvases and skips canvases below the minimum scan size", async () => {
  const ndl = ndlProvider();
  const body = manifest("https://creativecommons.org/publicdomain/mark/1.0/");
  const sequence = (body.sequences[0] as { canvases: Array<Record<string, unknown>> });
  sequence.canvases[0]!.width = 620;
  const works = await ndl.search({ ...query, page: 2 }, async () => jsonResponse(body));
  assert.equal(works.length, 1);
  assert.equal(works[0]?.image.url, "https://dl.ndl.go.jp/api/iiif/1879945/R0000002/full/960,/0/default.jpg");
});

test("NDL seed stays out of unrelated themes", async () => {
  const ndl = ndlProvider();
  let calls = 0;
  const works = await ndl.search({ ...query, theme: "fine-art" }, async () => {
    calls += 1;
    return jsonResponse(manifest("https://creativecommons.org/publicdomain/mark/1.0/"));
  });
  assert.deepEqual(works, []);
  assert.equal(calls, 0);
});
