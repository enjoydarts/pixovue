import assert from "node:assert/strict";
import test from "node:test";
import { fetchIndoor } from "../src/providers/indoor.ts";

test("reports indoor readings unavailable when the dedicated read credential is missing", async () => {
  let called = false;
  const result = await fetchIndoor({}, new Date("2026-12-20T10:00:00Z"), (async () => {
    called = true;
    return new Response("unexpected");
  }) as typeof fetch);
  assert.equal(called, false);
  assert.equal(result?.source, "vistink");
  assert.equal(result?.status, "unavailable");
  assert.equal(result?.payload, null);
});


test("reads validated live measurements with dedicated Vistink auth", async () => {
  const now = new Date("2026-12-20T10:00:00Z");
  const result = await fetchIndoor({ VISTINK_AMBIENT_READ_TOKEN: "reader" }, now, async (url, init) => {
    assert.equal(String(url), "https://api.vistink.com/v1/ambient");
    assert.equal(new Headers(init?.headers).get("Authorization"), "Bearer reader");
    return Response.json({temperatureC: 21.5, humidityPct: 45, observedAt: "2026-12-20T09:55:00Z", history:[
      {at: "2026-12-20T09:30:00Z", temperatureC: 20}, {at:"2026-12-20T09:55:00Z",temperatureC:21.5}]});
  });
  assert.equal(result?.status, "ok");
  assert.equal(result?.payload?.temperatureC, 21.5);
  assert.equal(result?.payload?.history?.length, 2);
});

test("does not display missing, stale or out of range observations", async () => {
  const now = new Date("2026-12-20T10:00:00Z"), env = { VISTINK_AMBIENT_READ_TOKEN: "reader" };
  assert.equal(await fetchIndoor(env, now, async () => Response.json({temperatureC:20,humidityPct:55,observedAt:"2026-12-20T08:30:00Z"})), null);
  assert.equal(await fetchIndoor(env, now, async () => Response.json({temperatureC:null,humidityPct:150,observedAt:now.toISOString()})), null);
  assert.equal((await fetchIndoor(env, now, async()=>new Response("{}",{status:404})))?.status,"unavailable");
});

test("accepts indoor history through six hours while excluding older, future and unordered points", async () => {
  const now = new Date("2026-12-20T10:00:00Z");
  const result = await fetchIndoor({ VISTINK_AMBIENT_READ_TOKEN: "reader" }, now, async () => Response.json({
    temperatureC: 21, humidityPct: 44, observedAt: "2026-12-20T09:58:00Z", history: [
      { at: "2026-12-20T04:00:00Z", temperatureC: 18 },
      { at: "2026-12-20T03:59:59Z", temperatureC: 17 },
      { at: "2026-12-20T05:00:00Z", temperatureC: 19 },
      { at: "2026-12-20T05:00:00Z", temperatureC: 19.1 },
      { at: "2026-12-20T10:01:00Z", temperatureC: 22 },
    ],
  }));
  assert.deepEqual(result?.payload?.history?.map(({ at }) => at), [
    "2026-12-20T04:00:00Z", "2026-12-20T05:00:00Z",
  ]);
});

test('preserves each valid indoor field when the other is absent', async () => {
  const now = new Date('2026-12-20T10:00:00Z');
  const env = { VISTINK_AMBIENT_READ_TOKEN: 'reader' };
  const at = '2026-12-20T09:58:00Z';
  const temperature = await fetchIndoor(env, now, async () => Response.json({
    observedAt: at, temperatureC: -10.5, history: [{ at }],
  }));
  assert.equal(temperature?.status, 'partial');
  assert.deepEqual(temperature?.payload, { temperatureC: -10.5, humidityPct: null, history: [{ at, temperatureC: null }] });
  const humidity = await fetchIndoor(env, now, async () => Response.json({ observedAt: at, humidityPct: 0 }));
  assert.equal(humidity?.status, 'partial');
  assert.deepEqual(humidity?.payload, { temperatureC: null, humidityPct: 0 });
});


test("aggregates dense indoor history without discarding histories over 24 records", async () => {
  const now = new Date("2026-12-20T10:00:00Z");
  const rows = Array.from({length: 72}, (_, i) => ({
    at: new Date(now.getTime() - (71-i)*5*60_000).toISOString(),
    temperatureC: 10 + i/10,
  }));
  const result = await fetchIndoor({VISTINK_AMBIENT_READ_TOKEN: "reader"}, now, async () => Response.json({
    observedAt: now.toISOString(), temperatureC: 17.1, humidityPct: 50, history: rows,
  }));
  const history = result?.payload?.history;
  assert.equal(history?.length, 24);
  assert.equal(history?.at(-1)?.at, "2026-12-20T10:00:00Z");
  assert.equal(history?.at(-1)?.temperatureC, 17.1);
  assert.ok(history?.every((row, i) => !i || Math.floor(Date.parse(row.at)/900_000) > Math.floor(Date.parse(history[i-1].at)/900_000)));
});
