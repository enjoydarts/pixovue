import assert from "node:assert/strict";
import test from "node:test";
import { fetchAstronomy, type AstronomyEnv } from "../src/providers/astronomy.ts";

const env: AstronomyEnv = {
  VISTINK_LOCATION_ORIGIN: "https://location.example/",
  VISTINK_LOCATION_READ_TOKEN: "test-only-token",
};
const now = new Date("2026-12-19T16:00:00Z"); // 2026-12-20 01:00 JST
const location = { latitude: 35.68, longitude: 139.76, label: "Tokyo", observedAt: "2026-12-19T15:59:00Z" };
const solar = { daily: {
  time: ["2026-12-20"],
  sunrise: ["2026-12-20T06:47"],
  sunset: ["2026-12-20T16:30"],
  moon_phase: [0.5],
} };

function json(value: unknown): Response {
  return new Response(JSON.stringify(value), { status: 200, headers: { "Content-Type": "application/json" } });
}

test("fetches date-specific JST sunrise and sunset and returns UTC instants", async () => {
  const calls: Array<{ url: URL; init?: RequestInit }> = [];
  const result = await fetchAstronomy(env, now, async (input, init) => {
    const url = new URL(String(input));
    calls.push({ url, init });
    return url.pathname === "/v1/location" ? json(location) : json(solar);
  });
  assert.equal(calls.length, 2);
  assert.equal(calls[0]!.url.origin, "https://location.example");
  assert.equal(calls[0]!.init?.redirect, "manual");
  assert.equal(new Headers(calls[0]!.init?.headers).get("authorization"), "Bearer test-only-token");
  assert.equal(calls[1]!.url.searchParams.get("latitude"), "35.680");
  assert.equal(calls[1]!.url.searchParams.get("longitude"), "139.760");
  assert.equal(calls[1]!.url.searchParams.get("timezone"), "Asia/Tokyo");
  assert.equal(calls[1]!.url.searchParams.get("daily"), "sunrise,sunset,moon_phase");
  assert.deepEqual(result?.payload, {
    date: "2026-12-20",
    sunrise: "2026-12-19T21:47:00Z",
    sunset: "2026-12-20T07:30:00Z",
    moonAge: 14.8,
  });
  assert.equal(result?.source, "open-meteo");
  assert.equal(result?.observedAt, "2026-12-19T15:59:00Z");
  assert.equal(result?.status, "ok");
});

test("accepts a legitimate polar null and marks the result partial", async () => {
  const result = await fetchAstronomy(env, now, async (input) =>
    new URL(String(input)).pathname === "/v1/location" ? json(location) : json({ daily: {
      time: ["2026-12-20"], sunrise: [null], sunset: ["2026-12-20T16:30"], moon_phase: [0.5],
    } }));
  assert.equal(result?.status, "partial");
  assert.equal(result?.payload?.sunrise, null);
  assert.equal(result?.payload?.sunset, "2026-12-20T07:30:00Z");
});

test("fails closed for stale, future, malformed, or non-HTTPS location sources", async () => {
  let calls = 0;
  const fetcher: typeof fetch = async (input) => {
    ++calls;
    return json(new URL(String(input)).pathname === "/v1/location"
      ? { ...location, observedAt: "2026-12-17T00:00:00Z" } : solar);
  };
  assert.equal(await fetchAstronomy(env, now, fetcher), null);
  assert.equal(calls, 1);
  assert.equal(await fetchAstronomy({ ...env, VISTINK_LOCATION_ORIGIN: "http://location.example/" }, now, fetcher), null);
  assert.equal(await fetchAstronomy({ ...env, VISTINK_LOCATION_READ_TOKEN: undefined }, now, fetcher), null);
});

test("fails closed on mismatched date and upstream failures", async () => {
  const badDate = await fetchAstronomy(env, now, async (input) =>
    new URL(String(input)).pathname === "/v1/location" ? json(location) : json({ daily: {
      time: ["2026-12-19"], sunrise: ["2026-12-19T06:47"], sunset: ["2026-12-19T16:30"],
    } }));
  assert.equal(badDate, null);
  assert.equal(await fetchAstronomy(env, now, async () => { throw new Error("offline"); }), null);
});

test("omits invalid moon phase instead of inventing lunar age", async () => {
  const result = await fetchAstronomy(env, now, async (input) =>
    new URL(String(input)).pathname === "/v1/location" ? json(location) : json({ daily: {
      time: ["2026-12-20"], sunrise: ["2026-12-20T06:47"], sunset: ["2026-12-20T16:30"], moon_phase: [null],
    } }));
  assert.equal(result?.payload?.moonAge, undefined);
  assert.equal(result?.status, "partial");
});
