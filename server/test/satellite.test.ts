import assert from "node:assert/strict";
import test from "node:test";
import type { R2Bucket } from "@cloudflare/workers-types";
import { encode } from "fast-png";
import { refreshSatellite, readSatelliteAsset, SATELLITE_LAYER, SATELLITE_ATTRIBUTION, type SatelliteEnv } from "../src/providers/satellite.ts";

const now = new Date("2026-12-23T06:00:00.000Z");
const domains = `<Domains xmlns:ows="http://www.opengis.net/ows/1.1"><DimensionDomain><ows:Identifier>time</ows:Identifier><Domain>2026-12-23T02:50:00Z/2026-12-23T05:40:00Z/PT10M</Domain></DimensionDomain></Domains>`;
function png(color = [15, 120, 200]) {
  const data = new Uint8Array(512 * 512 * 3);
  for (let y = 0; y < 512; y++) for (let x = 0; x < 512; x++) {
    const offset = (y * 512 + x) * 3;
    data[offset] = (x * 3 + y * 5 + color[0]!) & 255;
    data[offset + 1] = (x * 7 + y * 11 + color[1]!) & 255;
    data[offset + 2] = (x * 13 + y * 17 + color[2]!) & 255;
  }
  return encode({ width: 512, height: 512, data, depth: 8, channels: 3 });
}
function blankPng() {
  return encode({ width: 512, height: 512, data: new Uint8Array(512 * 512 * 4), depth: 8, channels: 4 });
}
function solidPng() {
  const data = new Uint8Array(512 * 512 * 3);
  for (let i = 0; i < data.length; i += 3) { data[i] = 12; data[i + 1] = 12; data[i + 2] = 12; }
  return encode({ width: 512, height: 512, data, depth: 8, channels: 3 });
}

function pngResponseBody(bytes: Uint8Array) {
  const copy = new Uint8Array(bytes.byteLength);
  copy.set(bytes);
  return new Blob([copy.buffer]);
}
function fakeBucket() {
  const records = new Map<string, { bytes: Uint8Array; httpMetadata: Record<string, string>; customMetadata: Record<string, string>; uploaded: Date }>();
  const bucket = {
    head: async (key: string) => records.has(key) ? ({ key }) : null,
    get: async (key: string) => {
      const item = records.get(key);
      if (!item) return null;
      return { key, body: new Response(pngResponseBody(item.bytes)).body!, httpMetadata: item.httpMetadata, customMetadata: item.customMetadata,
        json: async () => JSON.parse(new TextDecoder().decode(item.bytes)),
        arrayBuffer: async () => item.bytes.slice().buffer };
    },
    put: async (key: string, body: ArrayBuffer | ArrayBufferView | string, options?: {httpMetadata?:Record<string,string>;customMetadata?:Record<string,string>}) => {
      const bytes = typeof body === "string" ? new TextEncoder().encode(body) : new Uint8Array(body instanceof ArrayBuffer ? body : body.buffer.slice(body.byteOffset, body.byteOffset + body.byteLength));
      records.set(key, { bytes, httpMetadata: options?.httpMetadata ?? {}, customMetadata: options?.customMetadata ?? {}, uploaded: now });
      return { key };
    },
    list: async ({ prefix = "" } = {}) => ({ objects: [...records.entries()].filter(([key]) => key.startsWith(prefix)).map(([key, item]) => ({ key, uploaded: item.uploaded })) }),
    delete: async (keys: string | string[]) => { for (const key of Array.isArray(keys) ? keys : [keys]) records.delete(key); },
  };
  return { bucket: bucket as unknown as R2Bucket, records };
}
function enabledEnv(bucket: R2Bucket): SatelliteEnv {
  return { PIXOVUE_SATELLITE_ENABLED: "true", EARTH_IMAGES: bucket };
}
function providerFetch(image: Uint8Array, domain = domains, visit?: (url: URL) => void): typeof fetch {
  return (async (input: RequestInfo | URL) => {
    const url = new URL(String(input)); visit?.(url);
    if (url.searchParams.get("REQUEST") === "DescribeDomains") return new Response(domain, { status: 200, headers: { "content-type": "text/xml" } });
    if (url.searchParams.get("REQUEST") === "GetMap") return new Response(pngResponseBody(image), { status: 200, headers: { "content-type": "image/png" } });
    return new Response("missing", { status: 404 });
  }) as typeof fetch;
}

test("keeps satellite disabled without the explicit feature and R2 binding", async () => {
  let calls = 0;
  const fetcher = (async () => { calls++; return new Response(); }) as typeof fetch;
  const result = await refreshSatellite({}, now, fetcher);
  assert.equal(result.status, "disabled");
  assert.equal(result.asset_id, null);
  assert.equal(calls, 0);
});

test("uses bounded GIBS DescribeDomains and validated WMS image, stores a content-addressed asset", async () => {
  const { bucket, records } = fakeBucket();
  const image = png();
  const urls: URL[] = [];
  const snapshot = await refreshSatellite(enabledEnv(bucket), now, providerFetch(image, domains, (url) => urls.push(url)));
  assert.equal(snapshot.status, "fresh");
  assert.equal(snapshot.region_id, "japan");
  assert.equal(snapshot.layer_id, SATELLITE_LAYER);
  assert.equal(snapshot.observed_at, "2026-12-23T05:40:00Z");
  assert.equal(snapshot.asset_id?.length, 64);
  assert.equal(urls.length, 2);
  assert.equal(urls[0]!.searchParams.get("REQUEST"), "DescribeDomains");
  assert.equal(urls[0]!.searchParams.get("LAYER"), SATELLITE_LAYER);
  assert.match(urls[0]!.search, /TIME=.*\//);
  assert.equal(urls[1]!.searchParams.get("VERSION"), "1.1.1");
  assert.equal(urls[1]!.searchParams.get("BBOX"), "119,18,157,56");
  assert.equal(urls[1]!.searchParams.get("WIDTH"), "512");
  assert.equal(records.size, 2);
  const response = await readSatelliteAsset(enabledEnv(bucket), snapshot.asset_id!, now);
  assert.equal(response?.status, 200);
  assert.equal(response?.headers.get("content-type"), "image/png");
  assert.equal(response?.headers.get("content-length"), String(image.byteLength));
  assert.deepEqual(new Uint8Array(await response!.arrayBuffer()), image);
});

test("upgrades a legacy cached full-disk image to Japan at the same observation time", async () => {
  const { bucket, records } = fakeBucket();
  const timestamp = "2026-12-23T05:40:00Z";
  const legacyImage = png([21, 80, 135]);
  const legacyId = "a".repeat(64);
  records.set(`earth/satellite/images/${legacyId}.png`, {
    bytes: legacyImage,
    httpMetadata: { contentType: "image/png" },
    customMetadata: { layer_id: SATELLITE_LAYER },
    uploaded: now,
  });
  records.set("earth/satellite/latest.json", {
    bytes: new TextEncoder().encode(JSON.stringify({
      status: "fresh", observed_at: timestamp, fetched_at: now.toISOString(),
      expires_at: "2026-12-23T17:40:00Z", asset_id: legacyId, layer_id: SATELLITE_LAYER,
      attribution: SATELLITE_ATTRIBUTION, retry_after: null,
    })),
    httpMetadata: { contentType: "application/json" },
    customMetadata: {},
    uploaded: now,
  });
  const urls: URL[] = [];
  const refreshed = await refreshSatellite(enabledEnv(bucket), now, providerFetch(png([38, 97, 162]), domains,
    (url) => urls.push(url)));
  assert.equal(urls.filter((url) => url.searchParams.get("REQUEST") === "GetMap").length, 1);
  assert.equal(refreshed.observed_at, timestamp);
  assert.equal(refreshed.region_id, "japan");
  assert.notEqual(refreshed.asset_id, legacyId);
  assert.equal(await readSatelliteAsset(enabledEnv(bucket), refreshed.asset_id!, now)?.then((value) => value?.status), 200);
});

test("continues serving a valid unmarked legacy region when the provider is unavailable", async () => {
  const { bucket, records } = fakeBucket();
  const id = "b".repeat(64);
  records.set(`earth/satellite/images/${id}.png`, {
    bytes: png(),
    httpMetadata: { contentType: "image/png" },
    customMetadata: { layer_id: SATELLITE_LAYER },
    uploaded: now,
  });
  records.set("earth/satellite/latest.json", {
    bytes: new TextEncoder().encode(JSON.stringify({
      status: "fresh", observed_at: "2026-12-23T05:40:00Z", fetched_at: now.toISOString(),
      expires_at: "2026-12-23T17:40:00Z", asset_id: id, layer_id: SATELLITE_LAYER,
      attribution: SATELLITE_ATTRIBUTION, retry_after: null,
    })),
    httpMetadata: { contentType: "application/json" },
    customMetadata: {},
    uploaded: now,
  });
  const unavailable = (async () => new Response("", { status: 503 })) as typeof fetch;
  const fallback = await refreshSatellite(enabledEnv(bucket), now, unavailable);
  assert.equal(fallback.status, "stale");
  assert.equal(fallback.asset_id, id);
  assert.equal(fallback.region_id, undefined);
  const response = await readSatelliteAsset(enabledEnv(bucket), id, now);
  assert.equal(response?.status, 200);
});

test("rejects a transparent newest frame and falls back to an earlier rendered timestamp", async () => {
  const { bucket, records } = fakeBucket();
  const domain = domains.replace("05:40:00Z", "06:00:00Z");
  const blank = blankPng();
  const good = png();
  const calls: string[] = [];
  const fetcher = (async (input: RequestInfo | URL) => {
    const url = new URL(String(input));
    if (url.searchParams.get("REQUEST") === "DescribeDomains") return new Response(domain, { headers: { "content-type": "text/xml" } });
    const time = url.searchParams.get("TIME") ?? ""; calls.push(time);
    return new Response(pngResponseBody(time === "2026-12-23T05:40:00Z" ? good : time === "2026-12-23T05:50:00Z" ? solidPng() : blank), { headers: { "content-type": "image/png" } });
  }) as typeof fetch;
  const result = await refreshSatellite(enabledEnv(bucket), now, fetcher);
  assert.equal(result.status, "fresh");
  assert.equal(result.observed_at, "2026-12-23T05:40:00Z");
  assert.deepEqual(calls, ["2026-12-23T06:00:00Z", "2026-12-23T05:50:00Z", "2026-12-23T05:40:00Z"]);
  const response = await readSatelliteAsset(enabledEnv(bucket), result.asset_id!, now);
  assert.equal(response?.status, 200);
  assert.deepEqual(new Uint8Array(await response!.arrayBuffer()), good);
  assert.equal(records.size, 2);
});

test("bounds blank-frame fallback to six advertised timestamps", async () => {
  const { bucket } = fakeBucket();
  const domain = domains.replace("05:40:00Z", "06:00:00Z");
  let imageCalls = 0;
  const fetcher = (async (input: RequestInfo | URL) => {
    const url = new URL(String(input));
    if (url.searchParams.get("REQUEST") === "DescribeDomains") return new Response(domain, { headers: { "content-type": "text/xml" } });
    imageCalls++;
    return new Response(pngResponseBody(blankPng()), { headers: { "content-type": "image/png" } });
  }) as typeof fetch;
  const result = await refreshSatellite(enabledEnv(bucket), now, fetcher);
  assert.equal(result.status, "unavailable");
  assert.equal(result.asset_id, null);
  assert.equal(imageCalls, 6);
});

test("stops timestamp fallback immediately on 429 and supplies a bounded default retry delay", async () => {
  const { bucket } = fakeBucket();
  const domain = domains.replace("05:40:00Z", "06:00:00Z");
  let imageCalls = 0;
  const fetcher = (async (input: RequestInfo | URL) => {
    const url = new URL(String(input));
    if (url.searchParams.get("REQUEST") === "DescribeDomains") return new Response(domain, { headers: { "content-type": "text/xml" } });
    imageCalls++;
    return new Response("", { status: 429 });
  }) as typeof fetch;
  const result = await refreshSatellite(enabledEnv(bucket), now, fetcher);
  assert.equal(result.status, "unavailable");
  assert.equal(result.retry_after, 60);
  assert.equal(imageCalls, 1);
});

test("does not serve an older cached transparent image even when metadata looks valid", async () => {
  const { bucket, records } = fakeBucket();
  const id = "a".repeat(64);
  const metadata = { status: "fresh", observed_at: "2026-12-23T05:40:00Z", fetched_at: now.toISOString(),
    expires_at: "2026-12-23T17:40:00Z", asset_id: id, layer_id: SATELLITE_LAYER,
    attribution: SATELLITE_ATTRIBUTION, retry_after: null };
  records.set(`earth/satellite/images/${id}.png`, { bytes: blankPng(), httpMetadata: { contentType: "image/png" },
    customMetadata: { layer_id: SATELLITE_LAYER }, uploaded: now });
  records.set("earth/satellite/latest.json", { bytes: new TextEncoder().encode(JSON.stringify(metadata)),
    httpMetadata: { contentType: "application/json" }, customMetadata: {}, uploaded: now });
  assert.equal(await readSatelliteAsset(enabledEnv(bucket), id, now), null);
});

test("returns stale last good metadata when provider requests fail", async () => {
  const { bucket } = fakeBucket();
  const env = enabledEnv(bucket);
  const first = await refreshSatellite(env, now, providerFetch(png()));
  const failed = await refreshSatellite(env, new Date(now.getTime() + 30 * 60_000), (async () => new Response("", {status: 503})) as typeof fetch);
  assert.equal(failed.status, "stale");
  assert.equal(failed.asset_id, first.asset_id);
});

test("preserves the last image and exposes bounded Retry-After seconds after an upstream 429", async () => {
  const { bucket } = fakeBucket();
  const env = enabledEnv(bucket);
  const first = await refreshSatellite(env, now, providerFetch(png()));
  const rateLimited = (async () => new Response("", { status: 429, headers: { "retry-after": "120" } })) as typeof fetch;
  const result = await refreshSatellite(env, new Date(now.getTime() + 30 * 60_000), rateLimited);
  assert.equal(result.status, "stale");
  assert.equal(result.asset_id, first.asset_id);
  assert.equal(result.retry_after, 120);
});

test("skips a PNG upload when the newest observation timestamp has not changed", async () => {
  const { bucket, records } = fakeBucket();
  const env = enabledEnv(bucket);
  const image = png();
  const first = await refreshSatellite(env, now, providerFetch(image));
  let getMapCalls = 0;
  const second = await refreshSatellite(env, new Date(now.getTime() + 60_000), providerFetch(image, domains, (url) => {
    if (url.searchParams.get("REQUEST") === "GetMap") getMapCalls++;
  }));
  assert.equal(second.asset_id, first.asset_id);
  assert.equal(getMapCalls, 0);
  assert.equal(records.size, 2);
});

test("rejects oversized, HTML, malformed and wrong-sized image responses without replacing last good snapshot", async () => {
  const { bucket } = fakeBucket();
  const env = enabledEnv(bucket);
  const first = await refreshSatellite(env, now, providerFetch(png()));
  const nextDomain = domains.replace("05:40:00Z", "06:00:00Z");
  const badImageFetch = (contentType: string, body: Uint8Array): typeof fetch => (async (input: RequestInfo | URL) => {
    const url = new URL(String(input));
    if (url.searchParams.get("REQUEST") === "DescribeDomains") return new Response(nextDomain, { headers: { "content-type": "text/xml" } });
    return new Response(pngResponseBody(body), { headers: { "content-type": contentType } });
  }) as typeof fetch;
  for (const [contentType, body] of [["text/html", png()], ["image/png", new Uint8Array([1, 2, 3])], ["image/png", encode({width:1,height:1,data:new Uint8Array([0,0,0]),depth:8,channels:3})]] as const) {
    const result = await refreshSatellite(env, new Date(now.getTime() + 20_000), badImageFetch(contentType, body));
    assert.equal(result.status, "fresh");
    assert.equal(result.asset_id, first.asset_id);
  }
  const oversized = new Uint8Array(512 * 1024 + 1);
  const result = await refreshSatellite(env, new Date(now.getTime() + 20_000), badImageFetch("image/png", oversized));
  assert.equal(result.asset_id, first.asset_id);
});

test("refuses image reads with invalid or expired identifiers", async () => {
  const { bucket } = fakeBucket();
  assert.equal(await readSatelliteAsset(enabledEnv(bucket), "../secret", now), null);
  const snapshot = await refreshSatellite(enabledEnv(bucket), now, providerFetch(png()));
  assert.equal(await readSatelliteAsset(enabledEnv(bucket), snapshot.asset_id!, new Date(Date.parse(snapshot.expires_at))), null);
});
