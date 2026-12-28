import assert from "node:assert/strict";
import test from "node:test";
import { fetchJourney, fetchJourneyRollup, type JourneyEnv } from "../src/providers/journey.ts";
import { planJourneyMapAtLocation } from "../src/providers/journey-map.ts";
import type { D1Database } from "@cloudflare/workers-types";

const NOW = new Date("2026-12-20T10:15:00.000Z"); // 19:15 JST
const env: JourneyEnv = {
  GEOLOGKIT_ACCESS_TOKEN: "server-only-token",
  GEOLOGKIT_DEVICE_ID: "owned-device",
};

function response(structuredContent: unknown): Response {
  return new Response(JSON.stringify({ jsonrpc: "2.0", id: "pixovue", result: { structuredContent } }), {
    status: 200,
    headers: { "Content-Type": "application/json" },
  });
}
function textResponse(text: string): Response {
  return new Response(JSON.stringify({ jsonrpc: "2.0", id: "pixovue", result: { content: [{ type: "text", text }] } }), {
    status: 200,
    headers: { "Content-Type": "application/json" },
  });
}
function point(lat: number, lon: number, second: number) {
  return {
    observed_at: new Date(Date.parse("2026-12-20T00:00:00Z") + second * 1000).toISOString(),
    status: "ok", lat, lon, accuracy_m: 8, source: "gnss",
  };
}
function mockFetch(replies: unknown[], requests: RequestInit[]) {
  return (async (input: RequestInfo | URL, init?: RequestInit) => {
    requests.push(init ?? {});
    const item = replies.shift();
    if (String(input).startsWith("https://geoapi.heartrails.com/")) {
      return new Response(JSON.stringify(item), { status: 200 });
    }
    return response(item);
  }) as typeof fetch;
}

test("uses GeoLogKit read-scope trip summary for the current JST day", async () => {
  const requests: RequestInit[] = [];
  const result = await fetchJourney(env, NOW, mockFetch([
    { device_id: "owned-device", period: { from: "x", to: "y" },
      data: { distance_m: 12_456, moving_seconds: 100, stopped_seconds: null }, missing: [] },
  ], requests));
  assert.ok(result);
  assert.equal(result.payload?.date, "2026-12-20");
  assert.equal(result.payload?.distanceKm, 12.5);
  assert.equal(result.payload?.points, undefined);
  assert.equal(requests.length, 1);
  assert.equal(requests[0]?.headers && (requests[0].headers as Record<string, string>).Authorization,
    "Bearer server-only-token");
  const body = JSON.parse(String(requests[0]?.body));
  assert.deepEqual(body.params.arguments, {
    device_id: "owned-device", from: "2026-12-19T15:00:00Z", to: "2026-12-20T15:00:00Z",
  });
  assert.equal(JSON.stringify(result).includes("server-only-token"), false);
});

test("returns every successful measured segment point only with location consent", async () => {
  const requests: RequestInit[] = [];
  const rows = [
    point(35.000, 139.000, 0), point(35.001, 139.001, 30), point(35.002, 139.002, 60), point(35.003, 139.003, 90),
    point(35.010, 139.010, 600), point(35.011, 139.011, 630), point(35.012, 139.012, 660), point(35.013, 139.013, 690),
  ].map((row, index) => index === 1 ? { ...row, accuracy_m: 55 } : row);
  const locationEnv = { ...env, GEOLOGKIT_LOCATION_CONSENT: "true" };
  const result = await fetchJourney(locationEnv, NOW, mockFetch([
    { device_id: "owned-device", period: {}, data: { distance_m: 5000 }, missing: [] },
    { device_id: "owned-device", period: {}, data: rows, next_cursor: null, has_more: false, missing: [] },
    { device_id: "owned-device", data: { status: "ok", lat: 35.1, lon: 139.2, accuracy_m: 55, observed_at: "2026-12-20T10:00:00Z" } },
    { response: { location: [{ prefecture: "千葉県", city: "柏市", town: "柏一丁目", distance: 120 }] } },
  ], requests));
  assert.ok(result?.payload?.points);
  assert.equal(requests.length, 4);
  assert.equal(JSON.parse(String(requests[2]?.body)).params.name, "get_latest_location");
  const points = result.payload.points;
  assert.equal(points.length, 9);
  assert.equal(points[4], null);
  for (const p of points) if (p) {
    assert.ok(Number.isInteger(p.x) && p.x >= 0 && p.x <= 1000);
    assert.ok(Number.isInteger(p.y) && p.y >= 0 && p.y <= 1000);
  }
  const encoded = JSON.stringify(result);
  for (const location of rows) {
    assert.equal(encoded.includes(String(location.lat)), false);
    assert.equal(encoded.includes(String(location.lon)), false);
  }
  assert.equal(result.payload.locality, "最終測位 12/20 19:00 千葉県柏市周辺");
});

test("keeps an isolated successful GNSS fix available as a point", async () => {
  const onlyPoint = { ...point(35.12, 139.65, 0), accuracy_m: 55 };
  const result = await fetchJourney({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, mockFetch([
    { data: { distance_m: 0 } },
    { data: [onlyPoint], next_cursor: null, has_more: false },
    { device_id: "owned-device", data: onlyPoint },
    { response: { location: [] } },
  ], []));
  assert.equal(result?.payload?.routeStatus, "available");
  assert.equal(result?.payload?.points?.length, 1);
  assert.ok(result?.payload?.points?.[0]);
});

test("omits incomplete history when the bounded first page has more records", async () => {
  const rows = [point(35, 139, 0), point(35.001, 139.001, 30), point(35.002, 139.002, 60)];
  const result = await fetchJourney({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, mockFetch([
    { data: { distance_m: 1_000 } },
    { device_id: "owned-device", period: {}, data: rows, next_cursor: "next", has_more: true, missing: [] },
  ], []));
  assert.ok(result);
  assert.equal(result.payload?.points, undefined);
});

test("fails closed for missing credentials or malformed aggregate responses", async () => {
  assert.equal(await fetchJourney({}, NOW), null);
  const result = await fetchJourney(env, NOW, mockFetch([{ data: { distance_m: "unknown" } }], []));
  assert.equal(result, null);
});


test("reads a bounded multi-page day before simplifying the route", async () => {
  const requests: RequestInit[] = [];
  const rows = Array.from({length: 8}, (_, i) => point(35 + i * .001, 139 + i * .001, i * 30));
  const result = await fetchJourney({...env, GEOLOGKIT_LOCATION_CONSENT:"true"}, NOW, mockFetch([
    {data:{distance_m:2000}},
    {data: rows.slice(0,4), next_cursor: "page-2", has_more: true},
    {data: rows.slice(4), next_cursor:null, has_more:false},
    { device_id: "owned-device", data: { status: "no_fix" } },
    { response: { location: [{ prefecture: "東京都", city: "八王子市", town: "長房町", distance: 100 }] } },
  ],requests));
  assert.equal(requests.length,5);
  assert.equal(JSON.parse(String(requests[2]?.body)).params.arguments.cursor,"page-2");
  assert.ok(result?.payload?.points?.length);
  assert.ok(result.payload.points.length <= 128);
});

test("reads more than three history pages and samples across the complete JST-day route", async () => {
  const requests: RequestInit[] = [];
  const range = { from: "2026-12-19T15:00:00Z", to: NOW.toISOString().replace(/\.000Z$/, "Z") };
  const historyPage = (offset: number) => Array.from({ length: 1000 }, (_, i) => {
    const index = offset + i;
    return { observed_at: new Date(Date.parse(range.from) + index * 8_000).toISOString(),
      status: "ok", lat: 35 + index * 0.000001, lon: 139 + index * 0.000001,
      accuracy_m: 8, source: "gnss" };
  });
  const replies = [
    { device_id: "owned-device", period: range, data: { distance_m: 12_456 } },
    { device_id: "owned-device", period: range, data: historyPage(0), next_cursor: "page-2", has_more: true },
    { device_id: "owned-device", period: range, data: historyPage(1000), next_cursor: "page-3", has_more: true },
    { device_id: "owned-device", period: range, data: historyPage(2000), next_cursor: "page-4", has_more: true },
    { device_id: "owned-device", period: range, data: historyPage(3000), next_cursor: null, has_more: false },
    { device_id: "owned-device", data: { status: "no_fix" } },
  ];
  const api = (async (_url, init) => {
    if (String(_url).startsWith("https://geoapi.heartrails.com/")) return response({ response: { location: [] } });
    requests.push(init ?? {});
    const body = JSON.parse(String(init?.body));
    const item = replies.shift();
    if (body.params.name === "get_location_history" && requests.length === 2)
      return textResponse(JSON.stringify(item));
    return response(item);
  }) as typeof fetch;
  const result = await fetchJourneyRollup({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, api);
  assert.ok(result?.payload?.points);
  assert.equal(result.payload.date, "2026-12-20");
  assert.equal(Date.parse(result.expiresAt) - NOW.getTime(), 300_000);
  assert.equal(requests.length, 6);
  const historyCalls = requests.slice(1, 5).map((init) => JSON.parse(String(init.body)).params.arguments);
  assert.deepEqual(historyCalls.map((args) => args.cursor ?? null), [null, "page-2", "page-3", "page-4"]);
  assert.ok(result.payload.points.length <= 128);
  assert.ok(result.payload.points.length > 2);
  assert.equal(result.payload.routeStatus, "available");
});

test("does not publish partial route data when cursor history is malformed or fails", async () => {
  const range = { from: "2026-12-19T15:00:00Z", to: NOW.toISOString().replace(/\.000Z$/, "Z") };
  const brokenPages = [
    [
      { data: [point(35, 139, 0)], next_cursor: "repeat", has_more: true },
      { data: [point(35.001, 139.001, 30)], next_cursor: "repeat", has_more: true },
    ],
    [{ data: [point(35, 139, 0)], next_cursor: "", has_more: true }],
    [{ data: [point(35, 139, 0)], next_cursor: "next", has_more: true }, null],
  ] as const;
  for (const pages of brokenPages) {
    let history = 0;
    const api = (async (_url, init) => {
      const body = JSON.parse(String(init?.body));
      if (body.params.name === "get_trip_summary") return response({ device_id: "owned-device", period: range, data: { distance_m: 3210 } });
      if (body.params.name === "get_location_history") {
        const page = pages[history++];
        return page === null ? new Response("temporary failure", { status: 503 }) : response({ ...page, device_id: "owned-device", period: range });
      }
      return response({ device_id: "owned-device", data: { status: "no_fix" } });
    }) as typeof fetch;
    const result = await fetchJourneyRollup({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, api);
    assert.equal(result?.payload?.distanceKm, 3.2);
    assert.equal(result?.payload?.points, undefined);
    assert.equal(result?.payload?.routeStatus, "unavailable");
    assert.equal(Date.parse(result!.expiresAt) - NOW.getTime(), 60_000);
  }
});

test("keeps the relative route when a whole-day map cannot fit one GSI block", async () => {
  const range = { from: "2026-12-19T15:00:00Z", to: NOW.toISOString().replace(/\.000Z$/, "Z") };
  const rows = Array.from({ length: 1700 }, (_, index) => ({
    observed_at: new Date(Date.parse(range.from) + index * 20_000).toISOString(),
    status: "ok", lat: 0, lon: index * (30 / 1699), accuracy_m: 8, source: "gnss",
  }));
  const mapId = "00000000-0000-4000-8000-000000000001";
  const db = { prepare(sql: string) {
    assert.match(sql, /^SELECT id FROM journey_maps/);
    return { bind() { return { first: async () => ({ id: mapId }) }; } };
  } } as unknown as D1Database;
  const api = mockFetch([
    { device_id: "owned-device", period: range, data: { distance_m: 3_335_000 } },
    { device_id: "owned-device", period: range, data: rows.slice(0, 1000), next_cursor: "wide-2", has_more: true },
    { device_id: "owned-device", period: range, data: rows.slice(1000), next_cursor: null, has_more: false },
    { device_id: "owned-device", data: { status: "ok", lat: 0, lon: 30, accuracy_m: 8, observed_at: rows.at(-1)!.observed_at } },
  ], []);
  const result = await fetchJourneyRollup({ ...env, DB: db, GEOLOGKIT_LOCATION_CONSENT: "true", GEOLOGKIT_MAP_ENABLED: "true" }, NOW, api);
  assert.equal(result?.payload?.routeStatus, "available");
  assert.ok(result?.payload?.points && result.payload.points.length > 2);
  assert.equal(result?.payload?.map, undefined);
  assert.equal(result?.payload?.mapStatus, "insufficient");
});

test("shows a labeled last measured locality when today's route has no valid fixes", async () => {
  const requests: RequestInit[] = [];
  const lastFix = { device_id: "owned-device", data: { status: "ok", lat: 35.123456, lon: 139.654321,
    accuracy_m: 55, observed_at: "2026-12-19T22:36:30Z" } };
  const result = await fetchJourney({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, mockFetch([
    { data: { distance_m: 0 } },
    { data: [{ status: "no_fix" }, { status: "timeout" }], next_cursor: null, has_more: false },
    lastFix,
    { response: { location: [{ prefecture: "千葉県", city: "柏市", distance: 120 }] } },
  ], requests));
  assert.equal(result?.payload?.locality, "最終測位 12/20 07:36 千葉県柏市周辺");
  assert.equal(result?.payload?.distanceKm, 0);
  assert.equal(result?.payload?.routeStatus, "insufficient");
  assert.equal(result?.payload?.map, undefined);
  assert.equal(result?.payload?.points, undefined);
  assert.equal(JSON.parse(String(requests[2]?.body)).params.name, "get_latest_location");
  assert.equal(JSON.stringify(result).includes("35.123456"), false);
  assert.equal(JSON.stringify(result).includes("139.654321"), false);
});

test("shows a coarse map of the last successful fix even without today's accurate history", async () => {
  const mapId = "00000000-0000-4000-8000-000000000001";
  const plan = planJourneyMapAtLocation(35.123456, 139.654321);
  assert.ok(plan);
  assert.equal(plan.points, undefined);
  const db = { prepare(sql: string) {
    assert.match(sql, /^SELECT id FROM journey_maps/);
    return { bind(areaKey: string) {
      assert.equal(areaKey, plan.areaKey);
      return { first: async () => ({ id: mapId }) };
    } };
  } } as unknown as D1Database;
  const result = await fetchJourney({ ...env, DB: db, GEOLOGKIT_LOCATION_CONSENT: "true", GEOLOGKIT_MAP_ENABLED: "true" }, NOW, mockFetch([
    { data: { distance_m: 1200 } },
    { data: [{ status: "no_fix" }], next_cursor: null, has_more: false },
    { device_id: "owned-device", data: { status: "ok", lat: 35.123456, lon: 139.654321,
      accuracy_m: 55, observed_at: "2026-12-18T22:36:30Z" } },
    { response: { location: [{ prefecture: "千葉県", city: "柏市", distance: 120 }] } },
  ], []));
  assert.equal(result?.payload?.distanceKm, 1.2);
  assert.equal(result?.payload?.mapStatus, "ready");
  assert.deepEqual(result?.payload?.map, { id: mapId, width: 512, height: 512 });
  assert.equal(result?.payload?.points, undefined);
  assert.equal(result?.payload?.routeStatus, "insufficient");
  assert.equal(result?.payload?.locality, "最終測位 12/19 07:36 千葉県柏市周辺");
  assert.equal(JSON.stringify(result).includes("35.123456"), false);
  assert.equal(JSON.stringify(result).includes(plan.areaKey), false);
});

test("last measured locality is omitted for future, wrong-device or imprecise position", async () => {
  for (const [observedAt, accuracy, device] of [
    ["2026-12-20T10:16:00Z", 55, "owned-device"],
    ["2026-12-20T09:00:00Z", 1001, "owned-device"],
    ["2026-12-20T09:00:00Z", 55, "different-device"],
  ] as const) {
    const requests: RequestInit[] = [];
    const result = await fetchJourney({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, mockFetch([
      { data: { distance_m: 0 } }, { data: [], next_cursor: null, has_more: false },
      { device_id: device, data: { status: "ok", lat: 35.12, lon: 139.65, accuracy_m: accuracy, observed_at: observedAt } },
    ], requests));
    assert.equal(result?.payload?.locality, undefined);
    assert.equal(result?.payload?.distanceKm, 0);
    assert.equal(requests.length, 3);
  }
});


test("displays the last successful fix even from a prior year without assigning it to today's route", async () => {
  const requests: RequestInit[] = [];
  const result = await fetchJourney({ ...env, GEOLOGKIT_LOCATION_CONSENT: "true" }, NOW, mockFetch([
    { data: { distance_m: 0 } }, { data: [], next_cursor: null, has_more: false },
    { device_id: "owned-device", data: { status: "ok", lat: 35.12, lon: 139.65, accuracy_m: 55,
      observed_at: "2025-12-19T10:10:00Z" } },
    { response: { location: [{ prefecture: "千葉県", city: "柏市", distance: 120 }] } },
  ], requests));
  assert.equal(result?.payload?.locality, "最終測位 2025/12/19 19:10 千葉県柏市周辺");
  assert.equal(result?.payload?.points, undefined);
  assert.equal(result?.payload?.routeStatus, "insufficient");
});
