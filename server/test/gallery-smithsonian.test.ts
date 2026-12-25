import test from "node:test";
import assert from "node:assert/strict";
import { galleryProviders } from "../src/gallery/providers.ts";
import type { GalleryProvider } from "../src/gallery/model.ts";

const response = (body: unknown) => new Response(JSON.stringify(body), {
  status: 200,
  headers: { "Content-Type": "application/json" },
});

function provider(): GalleryProvider {
  const selected = galleryProviders({ GALLERY_SMITHSONIAN_API_KEY: "test-secret" })
    .find((entry) => entry.id === "smithsonian");
  assert.ok(selected);
  return selected;
}

test("Smithsonian resolves compact search hits through content before reading image media", async () => {
  const smithsonian = provider();
  const calls: URL[] = [];
  const details: Record<string, unknown> = {
    "synthetic:cc0": {
      metadata_usage: { access: "CC0" },
      online_media: { media: [{ type: "Images", usage: { access: "CC0" }, content: "https://ids.si.edu/ids/deliveryService?id=cc0" }] },
    },
    "synthetic:missing-rights": {
      online_media: { media: [{ type: "Images", content: "https://ids.si.edu/ids/deliveryService?id=missing" }] },
    },
    "synthetic:closed": {
      online_media: { media: [{ type: "Images", usage: { access: "Usage conditions apply" }, content: "https://ids.si.edu/ids/deliveryService?id=closed" }] },
    },
  };
  const fetcher: typeof fetch = async (input) => {
    const url = new URL(String(input));
    calls.push(url);
    if (url.pathname.endsWith("/search")) {
      assert.equal(url.searchParams.get("rows"), "12");
      assert.equal(url.searchParams.get("q"), "online_media_type:Images AND (painting)");
      return response({ response: { rows: Object.keys(details).map((id) => ({
        id, title: `Fixture ${id}`, content: { descriptiveNonRepeating: { data_source: "Synthetic Smithsonian" } },
      })) } });
    }
    const id = decodeURIComponent(url.pathname.split("/").at(-1) ?? "");
    const descriptiveNonRepeating = details[id];
    return response({ response: { content: {
      descriptiveNonRepeating,
      freetext: [{ label: "date", content: "1900" }, { label: "name", content: "Fixture artist" }],
    } } });
  };

  const works = await smithsonian.search({ theme: "fine-art", page: 1, limit: 3 }, fetcher);
  assert.equal(calls.length, 4, "one search and three content requests");
  assert.ok(calls.every((url) => url.searchParams.get("api_key") === "test-secret"));
  assert.ok(calls.slice(1).every((url) => url.pathname.startsWith("/openaccess/api/v1.0/content/")));
  assert.equal(works.length, 2);
  assert.equal(works[0]?.providerId, "synthetic:cc0");
  assert.equal(works[0]?.rights?.identifier, "CC0");
  assert.equal(works[0]?.metadataRights, "CC0 1.0 (Smithsonian Open Access)");
  assert.equal(works[1]?.providerId, "synthetic:missing-rights");
  assert.equal(works[1]?.rights, undefined);
  assert.equal(works[1]?.image.url, "https://ids.si.edu/ids/deliveryService?id=missing&max=780");
});

test("Smithsonian skips a failed detail record but preserves 429 backoff", async () => {
  const smithsonian = provider();
  let detailCalls = 0;
  const search = response({ response: { rows: [
    { id: "synthetic:one", title: "One", content: { descriptiveNonRepeating: {} } },
    { id: "synthetic:two", title: "Two", content: { descriptiveNonRepeating: {} } },
  ] } });
  const fetcher: typeof fetch = async (input) => {
    if (String(input).includes("/search?")) return search;
    detailCalls += 1;
    if (String(input).includes("synthetic%3Aone")) return new Response("missing", { status: 404 });
    return response({ response: { content: { descriptiveNonRepeating: {
      online_media: { media: [{ type: "Images", content: "https://ids.si.edu/ids/deliveryService?id=two" }] },
    } } } });
  };
  const works = await smithsonian.search({ theme: "fine-art", page: 1, limit: 2 }, fetcher);
  assert.equal(detailCalls, 2);
  assert.equal(works.length, 1);
  assert.equal(works[0]?.providerId, "synthetic:two");

  const throttledFetcher: typeof fetch = async (input) => {
    if (String(input).includes("/search?")) return response({ response: { rows: [
      { id: "synthetic:throttled", title: "Throttled", content: { descriptiveNonRepeating: {} } },
    ] } });
    return new Response("slow down", { status: 429, headers: { "Retry-After": "7" } });
  };
  await assert.rejects(
    smithsonian.search({ theme: "fine-art", page: 1, limit: 1 }, throttledFetcher),
    (error: unknown) => error instanceof Error && error.message.includes("source status 429"),
  );
});
