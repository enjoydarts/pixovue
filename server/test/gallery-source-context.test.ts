import test from "node:test";
import assert from "node:assert/strict";
import { galleryProviders } from "../src/gallery/providers.ts";
import type { GalleryProvider, GalleryQuery } from "../src/gallery/model.ts";

const query: GalleryQuery = { theme: "fine-art", page: 1, limit: 1 };
const response = (body: unknown) => new Response(JSON.stringify(body), {
  status: 200, headers: { "Content-Type": "application/json" },
});
const provider = (id: string): GalleryProvider => {
  const selected = galleryProviders({}).find((entry) => entry.id === id);
  assert.ok(selected, `${id} provider should be enabled`);
  return selected;
};

test("Cleveland carries the CC0 artwork description from its existing search response", async () => {
  const cleveland = provider("cleveland");
  let requests = 0;
  const works = await cleveland.search(query, async () => {
    requests++;
    return response({ data: [{ id: 5, accession_number: "fixture.5", share_license_status: "CC0",
      title: "Synthetic work", description: "A synthetic museum description.",
      images: { web: { url: "https://openaccess-cdn.clevelandart.org/fixture/web.jpg" } } }] });
  });
  assert.equal(requests, 1);
  assert.equal(works[0]?.description, "A synthetic museum description.");
});

test("Met carries medium and dimensions as factual tags from the object response", async () => {
  const met = provider("met");
  let requests = 0;
  const works = await met.search(query, async (input) => {
    requests++;
    return new URL(String(input)).pathname.endsWith("/search")
      ? response({ objectIDs: [101] })
      : response({ objectID: 101, title: "Synthetic work", isPublicDomain: true,
        objectName: "Painting", medium: "Oil on canvas", dimensions: "30 x 40 cm",
        primaryImageSmall: "https://images.metmuseum.org/CRDImages/aa/web-large/synthetic.jpg" });
  });
  assert.equal(requests, 2);
  assert.deepEqual(works[0]?.tags, ["Medium: Oil on canvas", "Dimensions: 30 x 40 cm"]);
});

test("AIC requests CC0 medium and dimensions fields and omits its CC BY description", async () => {
  const aic = provider("aic");
  let requestedFields = "";
  const works = await aic.search(query, async (input) => {
    requestedFields = new URL(String(input)).searchParams.get("fields") ?? "";
    return response({ data: [{ id: 7, title: "Synthetic work", image_id: "synthetic",
      is_public_domain: true, artwork_type_title: "Painting", medium_display: "Ink on paper",
      dimensions: "20 × 30 cm", description: "CC BY description must not be used." }] });
  });
  assert.match(requestedFields, /medium_display/u);
  assert.match(requestedFields, /dimensions/u);
  assert.doesNotMatch(requestedFields, /(?:^|,)description(?:,|$)/u);
  assert.deepEqual(works[0]?.tags, ["Painting", "Medium: Ink on paper", "Dimensions: 20 × 30 cm"]);
  assert.equal(works[0]?.description, undefined);
});
