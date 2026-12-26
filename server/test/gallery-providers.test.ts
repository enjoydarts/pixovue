import test from "node:test";
import assert from "node:assert/strict";
import { galleryProviders } from "../src/gallery/providers.ts";
import type { GalleryQuery, GalleryProvider } from "../src/gallery/model.ts";

const query: GalleryQuery = { theme: "fine-art", page: 1, limit: 3 };
const response = (body: unknown) => new Response(JSON.stringify(body), {
  status: 200,
  headers: { "Content-Type": "application/json" },
});
const provider = (id: string, env: Parameters<typeof galleryProviders>[0] = {}): GalleryProvider => {
  const selected = galleryProviders(env).find((entry) => entry.id === id);
  assert.ok(selected, `${id} provider should be enabled`);
  return selected;
};

test("key-gated and opt-in providers stay disabled by default", () => {
  const ids = galleryProviders({}).map((entry) => entry.id);
  assert.deepEqual(ids, ["aic", "met", "cleveland", "rijksmuseum", "japan-search"]);
  assert.equal(provider("ndl", { PIXOVUE_GALLERY_NDL_ENABLED: "true" }).id,"ndl");
});

test("AIC includes only records affirmatively marked public domain", async () => {
  const aic = provider("aic");
  const candidate = {
    id: 17, title: "Synthetic painting", image_id: "synthetic-image", is_public_domain: true,
    artist_title: "Synthetic artist", date_display: "1890", artwork_type_title: "Painting",
  };
  const fetcher: typeof fetch = async () => response({ data: [candidate, { ...candidate, id: 18, is_public_domain: false },
    { ...candidate, id: 19, title: "The Art of Painting", artwork_type_title: "Ceramic" },
    { ...candidate, id: 20, title: "Painting catalogue", artwork_type_title: "Book" }] });
  const works = await aic.search(query, fetcher);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.provider, "aic");
  assert.equal(works[0]?.rights?.identifier, "PD");
  assert.equal(works[0]?.image.url, "https://www.artic.edu/iiif/2/synthetic-image/full/843,/0/default.jpg");
});

test("AIC Fine Art accepts controlled visual-art types and rejects non-artwork media", async () => {
  const aic = provider("aic");
  let requestedUrl = "";
  const base = { image_id: "fixture-image", is_public_domain: true, date_display: "1900" };
  const fetcher: typeof fetch = async (input) => {
    requestedUrl = String(input);
    return response({ data: [
      { ...base, id: 1, title: "Painting", artwork_type_title: "Painting" },
      { ...base, id: 2, title: "Etching", artwork_type_title: "Print" },
      { ...base, id: 3, title: "The Art of Painting", artwork_type_title: "Ceramic" },
      { ...base, id: 4, title: "Painting catalogue", artwork_type_title: "Book" },
      { ...base, id: 5, title: "Watercolor study", artwork_type_title: null, classification_titles: ["Watercolors"],
        thumbnail: { width: 4800, height: 6400 } },
      { ...base, id: 6, title: "Ceramic painting plaque", artwork_type_title: null, classification_title: "Ceramics" },
    ] });
  };
  const works = await aic.search(query, fetcher);
  assert.deepEqual(works.map((work) => work.providerId), ["1", "2", "5"]);
  assert.equal(works[2]?.image.url, "https://www.artic.edu/iiif/2/fixture-image/full/600,/0/default.jpg");
  const fields = new URL(requestedUrl).searchParams.get("fields") ?? "";
  assert.equal(fields.includes("artwork_type_title"), true);
  assert.equal(fields.includes("classification_titles"), true);
});

test("AIC accepts API-compatible public-domain flags and the configured IIIF base", async () => {
  const aic = provider("aic");
  const fetcher: typeof fetch = async () => response({
    config: { iiif_url: "https://www.artic.edu/iiif/2/" },
    data: [
      { id: 7, title: "Numeric flag", image_id: "numeric", is_public_domain: 1, artwork_type_title: "Painting" },
      { id: 8, title: "String flag", image_id: "string", is_public_domain: "true", artwork_type_title: "Painting" },
    ],
  });
  const works = await aic.search(query, fetcher);
  assert.deepEqual(works.map((work) => work.providerId), ["7", "8"]);
  assert.equal(works[0]?.image.url, "https://www.artic.edu/iiif/2/numeric/full/843,/0/default.jpg");
});

test("Met skips failed individual objects and requires explicit public domain plus approved image host", async () => {
  const met = provider("met");
  let request = 0;
  const fetcher: typeof fetch = async () => {
    request += 1;
    if (request === 1) return response({ objectIDs: [101, 102, 103] });
    if (request === 2) return new Response("unavailable", { status: 503 });
    if (request === 3) return response({ objectID: 102, title: "Synthetic work", isPublicDomain: true, objectName: "Painting",
      primaryImageSmall: "https://images.metmuseum.org/CRDImages/aa/web-large/synthetic.jpg", objectURL: "ignored" });
    return response({ objectID: 103, title: "Bad host", isPublicDomain: true, objectName: "Painting",
      primaryImageSmall: "https://evil.example/synthetic.jpg" });
  };
  const works = await met.search(query, fetcher);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.providerId, "102");
  assert.equal(works[0]?.rights?.identifier, "PD");
});

test("Met Fine Art searches the painting department and rejects title-only matches and facsimiles", async () => {
  const met = provider("met");
  const requested: string[] = [];
  const fixtures: Record<number, unknown> = {
    201: { objectID: 201, title: "The Art of Painting", isPublicDomain: true,
      objectName: "Figurine", classification: "Ceramics-Porcelain", medium: "Hard-paste porcelain",
      primaryImageSmall: "https://images.metmuseum.org/CRDImages/aa/web-large/porcelain.jpg" },
    202: { objectID: 202, title: "Facsimile painting of an ancient tomb", isPublicDomain: true,
      objectName: "Facsimile", classification: "Egyptian Art", medium: "Paper",
      primaryImageSmall: "https://images.metmuseum.org/CRDImages/aa/web-large/facsimile.jpg" },
    203: { objectID: 203, title: "Scroll Painting of Horse", isPublicDomain: true,
      objectName: "Scroll painting", classification: "Asian Art", medium: "Ink on paper",
      primaryImageSmall: "https://images.metmuseum.org/CRDImages/aa/web-large/scroll.jpg" },
  };
  const fetcher: typeof fetch = async (input) => {
    const url = new URL(String(input));
    requested.push(url.href);
    if (url.pathname.endsWith("/search")) return response({ objectIDs: [201, 202, 203] });
    return response(fixtures[Number(url.pathname.split("/").pop())]);
  };
  const works = await met.search(query, fetcher);
  assert.deepEqual(works.map((work) => work.providerId), ["203"]);
  const search = new URL(requested[0]!);
  assert.equal(search.searchParams.has("medium"), false);
  assert.equal(search.searchParams.get("departmentId"), "11");
});

test("Met propagates throttling instead of hiding a provider-level 429", async () => {
  const met = provider("met");
  let request = 0;
  const fetcher: typeof fetch = async () => {
    request += 1;
    return request === 1 ? response({ objectIDs: [101] }) : new Response("slow down", { status: 429, headers: { "Retry-After": "7" } });
  };
  await assert.rejects(met.search(query, fetcher), (error: unknown) =>
    error instanceof Error && error.message.includes("source status 429")
  );
});

test("Europeana keeps its key in the header and checks the per-record image license", async () => {
  const europeana = provider("europeana", { GALLERY_EUROPEANA_API_KEY: "fixture-secret" });
  let requestedUrl = "";
  let sentKey: string | null = null;
  const fetcher: typeof fetch = async (input, init) => {
    requestedUrl = String(input);
    sentKey = new Headers(init?.headers).get("X-Api-Key");
    return response({ items: [
      { id: "/2020601/fixture", title: ["Synthetic Europeana record"], rights: ["http://creativecommons.org/publicdomain/zero/1.0/"],
        edmPreview: ["https://api.europeana.eu/thumbnail/v3/400/synthetic.jpg"], dataProvider: ["Synthetic archive"] },
      { id: "/2020601/cc-by", title: ["CC BY fixture"], rights: ["http://creativecommons.org/licenses/by/4.0/"],
        edmPreview: ["https://api.europeana.eu/thumbnail/v3/400/cc-by.jpg"] },
      { id: "/2020601/hostile", title: ["Hostile fixture"], rights: ["http://creativecommons.org/publicdomain/mark/1.0/"],
        edmPreview: ["https://outside.example/image.jpg"] },
    ] });
  };
  const works = await europeana.search(query, fetcher);
  assert.equal(sentKey, "fixture-secret");
  assert.equal(new URL(requestedUrl).searchParams.has("api_key"), false);
  assert.equal(works.length, 2);
  assert.equal(works[0]?.rights?.identifier, "CC0");
  assert.equal(works[0]?.providerId, "2020601/fixture");
  assert.equal(works[1]?.providerId, "2020601/cc-by");
  assert.equal(works[1]?.rights?.identifier, "CC BY");
  assert.equal(works[1]?.rights?.url, "https://creativecommons.org/licenses/by/4.0/");
});

test("Europeana accepts a safe preview without rights metadata but rejects explicit denial", async () => {
  const europeana = provider("europeana", { GALLERY_EUROPEANA_API_KEY: "fixture-secret" });
  const fetcher: typeof fetch = async () => response({ items: [
    { id: "/2020601/no-rights", title: ["Rights-missing fixture"], edmPreview: ["https://api.europeana.eu/thumbnail/v3/400/no-rights.jpg"] },
    { id: "/2020601/denied", title: ["Denied fixture"], rights: ["In Copyright"], edmPreview: ["https://api.europeana.eu/thumbnail/v3/400/denied.jpg"] },
    { id: "/2020601/no-distribute", title: ["No-distribute fixture"], previewNoDistribute: true, edmPreview: ["https://api.europeana.eu/thumbnail/v3/400/no-distribute.jpg"] },
  ] });
  const works = await europeana.search(query, fetcher);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.rights?.identifier, undefined);
  assert.equal(works[0]?.rights?.url, undefined);
});

test("Smithsonian accepts missing rights metadata but rejects explicitly closed media", async () => {
  const smithsonian = provider("smithsonian", { GALLERY_SMITHSONIAN_API_KEY: "fixture-secret" });
  let requestedUrl = "";
  const fetcher: typeof fetch = async (input) => {
    requestedUrl = String(input);
    return response({ response: { rows: [
      { id: "synthetic:cc0", title: "Synthetic Smithsonian object", content: {
        descriptiveNonRepeating: { metadata_usage: { access: "CC0" }, data_source: "Synthetic museum", online_media: { media: [
          { type: "Images", usage: { access: "CC0" }, content: "https://ids.si.edu/ids/deliveryService?id=synthetic" },
        ] } }, freetext: [{ label: "date", content: "1900" }],
      } },
      { id: "synthetic:restricted", title: "Restricted fixture", content: {
        descriptiveNonRepeating: { metadata_usage: { access: "Usage conditions apply" }, online_media: { media: [
          { type: "Images", usage: { access: "Usage conditions apply" }, content: "https://ids.si.edu/ids/deliveryService?id=restricted" },
        ] } },
      } },
      { id: "synthetic:missing-rights", title: "Missing rights fixture", content: {
        descriptiveNonRepeating: { online_media: { media: [
          { type: "Images", content: "https://ids.si.edu/ids/deliveryService?id=missing-rights" },
        ] } },
      } },
    ] } });
  };
  const works = await smithsonian.search(query, fetcher);
  assert.equal(new URL(requestedUrl).searchParams.get("api_key"), "fixture-secret");
  assert.equal(works.length, 2);
  assert.equal(works[0]?.providerId, "synthetic:cc0");
  assert.equal(works[0]?.rights?.identifier, "CC0");
  assert.equal(works[1]?.providerId, "synthetic:missing-rights");
  assert.equal(works[1]?.rights, undefined);
});

test("Cleveland requires share_license_status CC0", async () => {
  const cleveland = provider("cleveland");
  const fetcher: typeof fetch = async () => response({ data: [
    { id: 5, accession_number: "fixture.5", share_license_status: "CC0", title: "Synthetic Cleveland object",
      images: { web: { url: "https://openaccess-cdn.clevelandart.org/fixture/fixture_web.jpg" } }, creators: [] },
    { id: 6, accession_number: "fixture.6", share_license_status: "Other", title: "Restricted fixture",
      images: { web: { url: "https://openaccess-cdn.clevelandart.org/fixture/other_web.jpg" } }, creators: [] },
  ] });
  const works = await cleveland.search(query, fetcher);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.provider, "cleveland");
  assert.equal(works[0]?.rights?.identifier, "CC0");
});

test("Rijksmuseum requires image and metadata rights on the exact linked objects", async () => {
  const rijksmuseum = provider("rijksmuseum");
  const fetcher: typeof fetch = async (input) => {
    const url = String(input);
    if (url === "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting") {
      return response({ orderedItems: [{ id: "https://id.rijksmuseum.nl/12345", type: "HumanMadeObject" }] });
    }
    assert.equal(url, "https://data.rijksmuseum.nl/12345?_profile=la-framed");
    return response({
      id: "https://id.rijksmuseum.nl/12345",
      type: "HumanMadeObject",
      identified_by: [{ type: "Name", content: "Synthetic Rijksmuseum work" }, { type: "Identifier", content: "SK-C-1" }],
      produced_by: { part: [{ carried_out_by: [{ notation: [{ "@value": "Synthetic creator" }] }] }],
        timespan: { identified_by: [{ type: "Name", content: "1900" }] } },
      subject_of: [
        { digitally_carried_by: [{ type: "DigitalObject", access_point: [
          { id: "https://iiif.micr.io/fixture/full/max/0/default.jpg" },
        ], referred_to_by: [{ content: "https://creativecommons.org/publicdomain/mark/1.0/" }] }] },
        { subject_to: [{ classified_as: [{ id: "https://creativecommons.org/publicdomain/zero/1.0/", type: "Type" }] }] },
      ],
    });
  };
  const works = await rijksmuseum.search(query, fetcher);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.rights?.identifier, "PDM");
  assert.equal(works[0]?.image.url, "https://iiif.micr.io/fixture/full/843,/0/default.jpg");
  assert.equal(works[0]?.creator, "Synthetic creator");
});

test("Rijksmuseum follows the documented HumanMadeObject to VisualItem to DigitalObject image chain", async () => {
  const rijksmuseum = provider("rijksmuseum");
  const requested: string[] = [];
  const fetcher: typeof fetch = async (input) => {
    const url = String(input);
    requested.push(url);
    if (url === "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting") {
      return response({ orderedItems: [{ id: "https://id.rijksmuseum.nl/200107928", type: "HumanMadeObject" }] });
    }
    if (url === "https://data.rijksmuseum.nl/200107928?_profile=la-framed") {
      return response({ id: "https://id.rijksmuseum.nl/200107928", type: "HumanMadeObject",
        identified_by: [{ type: "Name", content: "Synthetic Rijksmuseum work" }],
        shows: [{ id: "https://id.rijksmuseum.nl/202107928", type: "VisualItem" }] });
    }
    if (url === "https://data.rijksmuseum.nl/202107928?_profile=la-framed") {
      return response({ id: "https://id.rijksmuseum.nl/202107928", type: "VisualItem",
        subject_to: [{ id: "http://creativecommons.org/publicdomain/mark/1.0/", type: "Right" }],
        digitally_shown_by: [{ id: "https://id.rijksmuseum.nl/500711199912110510799100", type: "DigitalObject" }] });
    }
    assert.equal(url, "https://data.rijksmuseum.nl/500711199912110510799100?_profile=la-framed");
    return response({ id: "https://id.rijksmuseum.nl/500711199912110510799100", type: "DigitalObject",
      access_point: [{ id: "https://iiif.micr.io/PJEZO/full/max/0/default.jpg", type: "DigitalObject" }] });
  };
  const works = await rijksmuseum.search(query, fetcher);
  assert.equal(works.length, 1, requested.join("\n"));
  assert.equal(works[0]?.providerId, "200107928");
  assert.equal(works[0]?.rights?.identifier, "PDM");
  assert.equal(works[0]?.image.url, "https://iiif.micr.io/PJEZO/full/843,/0/default.jpg");
});

test("Rijksmuseum rejects the documented image chain when the VisualItem has no recognized rights", async () => {
  const rijksmuseum = provider("rijksmuseum");
  const fetcher: typeof fetch = async (input) => {
    const url = String(input);
    if (url === "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting") {
      return response({ orderedItems: [{ id: "https://id.rijksmuseum.nl/200107928", type: "HumanMadeObject" }] });
    }
    if (url === "https://data.rijksmuseum.nl/200107928?_profile=la-framed") return response({ type: "HumanMadeObject",
      identified_by: [{ type: "Name", content: "Synthetic restricted work" }],
      shows: [{ id: "https://id.rijksmuseum.nl/202107928", type: "VisualItem" }] });
    if (url === "https://data.rijksmuseum.nl/202107928?_profile=la-framed") return response({ type: "VisualItem",
      subject_to: [{ classified_as: [{ id: "https://creativecommons.org/licenses/by/4.0/" }] }],
      digitally_shown_by: [{ id: "https://id.rijksmuseum.nl/500711199912110510799100", type: "DigitalObject" }] });
    return response({ type: "DigitalObject", access_point: [{ id: "https://iiif.micr.io/PJEZO/full/max/0/default.jpg" }] });
  };
  assert.deepEqual(await rijksmuseum.search(query, fetcher), []);
});

test("Rijksmuseum uses supported creator and description search parameters", async () => {
  const rijksmuseum = provider("rijksmuseum");
  let requestedUrl = "";
  const fetcher: typeof fetch = async (input) => {
    requestedUrl = String(input);
    return response({ orderedItems: [] });
  };
  await rijksmuseum.search({ ...query, author: "Rembrandt", search: "Night Watch" }, fetcher);
  const parsed = new URL(requestedUrl);
  assert.equal(parsed.searchParams.get("type"), "painting");
  assert.equal(parsed.searchParams.get("creator"), "Rembrandt");
  assert.equal(parsed.searchParams.get("description"), "Night Watch");
  assert.equal(parsed.searchParams.get("imageAvailable"), "true");
});

test("Rijksmuseum bounds page traversal and linked-object checks to six discovery requests", async () => {
  const rijksmuseum = provider("rijksmuseum");
  const requested: string[] = [];
  const fetcher: typeof fetch = async (input) => {
    const url = String(input);
    requested.push(url);
    if (url === "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting") {
      return response({ orderedItems: [], next: { id: "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting&page=2" } });
    }
    if (url.includes("page=2")) {
      return response({ orderedItems: [], next: { id: "https://data.rijksmuseum.nl/search/collection?imageAvailable=true&type=painting&page=3" } });
    }
    if (url.includes("page=3")) {
      return response({ orderedItems: [{ id: "https://id.rijksmuseum.nl/300" }] });
    }
    if (url === "https://data.rijksmuseum.nl/300?_profile=la-framed") {
      return response({ type: "HumanMadeObject", identified_by: [{ type: "Name", content: "Budgeted work" }],
        shows: [{ id: "https://id.rijksmuseum.nl/301" }] });
    }
    if (url === "https://data.rijksmuseum.nl/301?_profile=la-framed") {
      return response({ type: "VisualItem", subject_to: [{ id: "https://creativecommons.org/publicdomain/mark/1.0/" }],
        digitally_shown_by: [{ id: "https://id.rijksmuseum.nl/302" }] });
    }
    return response({ type: "DigitalObject", access_point: [{ id: "https://iiif.micr.io/BUDGET/full/max/0/default.jpg" }] });
  };
  const works = await rijksmuseum.search({ ...query, page: 9 }, fetcher);
  assert.equal(requested.length, 6);
  assert.equal(works.length, 1);
});

test('provider descriptions respect both UTF-8 storage and sentence boundaries, including saved excerpts', async () => {
  const { galleryDescription } = await import('../src/gallery/model.ts');
  const opening = '川沿いには、木々と橋が描かれています。';
  const long = opening + '青'.repeat(200) + '。';
  assert.equal(galleryDescription(long, 180), opening + '（抜粋）');
  assert.equal(galleryDescription(long.slice(0, 180), 180), opening + '（抜粋）');
  assert.equal(galleryDescription(long.slice(0, 150), 150), opening + '（抜粋）');
  const wide = '𠮷'.repeat(105) + '。' + '山'.repeat(40) + '。';
  const compact = galleryDescription(wide, 150);
  assert.ok(compact && compact.endsWith('。（抜粋）') && Buffer.byteLength(compact) <= 512);
  assert.equal(galleryDescription(compact, 150), compact);
  assert.equal(galleryDescription('A blue lake. ' + 'a'.repeat(250), 180), 'A blue lake.（抜粋）');
  assert.equal(galleryDescription('岸辺の人物', 180), '岸辺の人物');
  assert.equal(galleryDescription('山'.repeat(181), 180), undefined);
});
