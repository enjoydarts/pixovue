import assert from "node:assert/strict";
import test from "node:test";
import { coarseLocalityCoordinates, resolveCoarseLocality } from "../src/providers/locality.ts";

test("rounds location to a coarse grid before external municipality lookup", async () => {
  const precise = [35.681236, 139.767125] as const;
  const expected = coarseLocalityCoordinates(...precise);
  assert.ok(expected);
  assert.ok(Math.abs(expected[0] - precise[0]) <= 0.01);
  assert.ok(Math.abs(expected[1] - precise[1]) <= 0.01);
  const requested: URL[] = [];
  const label = await resolveCoarseLocality(...precise, (async (input) => {
    requested.push(new URL(String(input)));
    return new Response(JSON.stringify({ response: { location: [
      { prefecture: "東京都", city: "八王子市", town: "長房町", distance: 100 },
    ] } }), { status: 200 });
  }) as typeof fetch);
  assert.equal(requested.length, 1);
  assert.equal(requested[0]!.searchParams.get("x"), expected[1].toFixed(2));
  assert.equal(requested[0]!.searchParams.get("y"), expected[0].toFixed(2));
  assert.notEqual(requested[0]!.searchParams.get("x"), precise[1].toFixed(6));
  assert.notEqual(requested[0]!.searchParams.get("y"), precise[0].toFixed(6));
  assert.equal(label, "東京都八王子市周辺");
  assert.equal(label?.includes("長房町"), false);
});

test("fails closed for invalid coordinates, malformed data, and non-municipal names", async () => {
  assert.equal(coarseLocalityCoordinates(50, 130), null);
  let calls = 0;
  const invalid = await resolveCoarseLocality(35, 139, (async () => {
    calls++;
    return new Response(JSON.stringify({ response: { location: [
      { prefecture: "東京都", city: "東京都", distance: 10 },
      { prefecture: "東京都", city: "東京都", distance: 2 },
    ] } }), { status: 200 });
  }) as typeof fetch);
  assert.equal(calls, 1);
  assert.equal(invalid, null);
  assert.equal(await resolveCoarseLocality(35, 139, (async () => new Response("bad", { status: 503 })) as typeof fetch), null);
});
