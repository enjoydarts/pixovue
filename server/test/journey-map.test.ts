import assert from "node:assert/strict";
import test from "node:test";
import { planJourneyMap, fetchJourneyMapPng } from "../src/providers/journey-map.ts";
import { sampleJourneyPath } from "../src/providers/journey-path.ts";

function point(lat: number, lon: number, n: number) {
  return { lat, lon, observed_at: new Date(Date.UTC(2026, 11, 20, 0, 0, n)).toISOString(), status: "ok", source: "gnss", accuracy_m: 6 };
}
function be32(b: Uint8Array, i: number, n: number) { new DataView(b.buffer).setUint32(i, n); }
function crc(b: Uint8Array) { let c = -1; for (const v of b) { c ^= v; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return (c ^ -1) >>> 0; }
function chunk(type: string, data: Uint8Array) { const b = new Uint8Array(data.length + 12); be32(b, 0, data.length); for (let i=0;i<4;i++) b[4+i]=type.charCodeAt(i); b.set(data,8); be32(b,data.length+8,crc(b.subarray(4,data.length+8))); return b; }
async function tile(r: number, g: number, b: number) {
  const raw = new Uint8Array(256 * (256 * 3 + 1));
  for (let y=0;y<256;y++) for (let x=0;x<256;x++) { const i=y*769+1+x*3; raw[i]=r; raw[i+1]=g; raw[i+2]=b; }
  const compressed = new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new CompressionStream("deflate"))).arrayBuffer());
  const ihdr = new Uint8Array(13); be32(ihdr,0,256);be32(ihdr,4,256);ihdr.set([8,2,0,0,0],8);
  const parts=[new Uint8Array([137,80,78,71,13,10,26,10]),chunk("IHDR",ihdr),chunk("IDAT",compressed),chunk("IEND",new Uint8Array())];
  const out=new Uint8Array(parts.reduce((s,p)=>s+p.length,0));let i=0;for(const p of parts){out.set(p,i);i+=p.length;}return out;
}

test("plans a coarse GSI area and keeps an isolated successful GNSS fix visible", () => {
  const plan = planJourneyMap([point(35.68,139.76,0)]);
  assert.ok(plan); assert.equal(plan.tiles.length,4); assert.ok(plan.tiles.every(t=>t.z<=12));
  assert.equal(plan.points?.length,1);
  assert.ok(plan.points?.[0]);
  assert.equal(plan.tiles[0]!.x % 2,0); assert.equal(plan.tiles[0]!.y % 2,0);
  assert.equal(planJourneyMap([{...point(35,139,0),source:"wifi"}]),null);
});

test("plots segment endpoints and preserves missing-fix gaps", () => {
  const rows=[point(35,139,0),point(35.005,139,30),point(35.01,139,60),point(35.015,139,90),
    {...point(35.02,139,120),status:"error"},point(35.03,139,180),point(35.035,139,210),point(35.04,139,240),point(35.045,139,270)];
  const plan=planJourneyMap(rows); assert.ok(plan?.points);
  assert.ok(plan.points.includes(null));
  assert.ok(plan.points.filter(Boolean).length>=2);
  for (const p of plan.points) if (p) assert.ok(Number.isInteger(p.x)&&p.x>=0&&p.x<=1000&&Number.isInteger(p.y)&&p.y>=0&&p.y<=1000);
});

test("keeps a return path connected when every fix is valid", () => {
  const rows = [0, .005, .01, .002, .007, .012, .017].map((dy, i) => point(35 + dy, 139, i * 30));
  const plan = planJourneyMap(rows);
  assert.ok(plan?.points);
  assert.equal(plan.points.includes(null), false);
  assert.equal(plan.points[0] === null, false);
  assert.equal(plan.points.at(-1) === null, false);
});

test("a distant isolated GNSS fix does not zoom a continuous journey route out to the world", () => {
  const route = [point(35, 139, 0), point(35.002, 139, 30), point(35.004, 139, 60)];
  const expected = planJourneyMap(route)!;
  const withOutlier = planJourneyMap([
    ...route,
    point(43, 145, 180),
  ])!;
  assert.equal(withOutlier.areaKey, expected.areaKey);
  assert.deepEqual(withOutlier.points, expected.points);
});

test("plots successful GNSS fixes with accuracy above 30m and stationary fixes", () => {
  const rows = [0, 1, 2].map((i) => ({ ...point(35, 139, i * 30), accuracy_m: 55 }));
  const plan = planJourneyMap(rows);
  assert.equal(plan?.points?.length, 1);
  assert.ok(plan?.points?.[0]);
});

test("bounded route preserves valid separators even with many short runs", () => {
  const rows = Array.from({length: 60}, (_, run) =>
    [0, .005, .01, .015].map((dy, i) => point(35 + dy, 139, run * 300 + i * 30))).flat();
  const plan = planJourneyMap(rows);
  assert.ok(plan?.points);
  assert.ok(plan.points.length <= 128);
  assert.ok(plan.points.every((p, i, all) => p !== null || (i > 0 && i < all.length - 1 && all[i - 1] !== null && all[i + 1] !== null)));
});

test("samples across the complete segment sequence and keeps the latest endpoint", () => {
  const segments = Array.from({length:100}, (_, run) => [`${run}:first`, `${run}:last`]);
  const sampled = sampleJourneyPath(segments, 20);
  assert.ok(sampled.length <= 20);
  assert.equal(sampled[0], "0:first");
  assert.equal(sampled.at(-1), "99:last");
  assert.ok(sampled.includes(null));
  assert.equal(sampleJourneyPath([["older", "newest"]], 1)[0], "newest");
});

test("keeps every segment with a separator when one sample each fits", () => {
  const segments = Array.from({length:20}, (_, run) => [`${run}:first`, `${run}:middle`, `${run}:last`]);
  const sampled = sampleJourneyPath(segments, 39);
  assert.equal(sampled.length, 39);
  assert.equal(sampled.filter((point) => point === null).length, 19);
  assert.equal(sampled[0], "0:first");
  assert.equal(sampled.at(-1), "19:last");
});

test("plans every returned row beyond 3000 and includes a plausible later precise singleton", () => {
  const rows = Array.from({length:3000}, (_, i) => point(35 + i * .00001, 139, i));
  rows.push({...point(35.1, 139.1, 3599), accuracy_m:6});
  const plan = planJourneyMap(rows);
  assert.ok(plan?.points);
  assert.ok(plan.points.length <= 128);
  assert.ok(plan.points.includes(null));
  const latest = rows.at(-1)!;
  const n = 2 ** plan.tiles[0]!.z;
  const lat = latest.lat as number, lon = latest.lon as number;
  const radians = lat * Math.PI / 180;
  const worldX = Math.max(0, Math.min(n - 1e-9, (lon + 180) / 360 * n));
  const worldY = Math.max(0, Math.min(n - 1e-9, (1 - Math.asinh(Math.tan(radians)) / Math.PI) / 2 * n));
  const expected = {
    x: Math.round(Math.round((worldX - plan.tiles[0]!.x) * 256 / 4) * 4 / 512 * 1000),
    y: Math.round(Math.round((worldY - plan.tiles[0]!.y) * 256 / 4) * 4 / 512 * 1000),
  };
  assert.deepEqual(plan.points.at(-1), expected);
});

test("does not include an implausible precise singleton in continuous-route bounds", () => {
  const route=[point(35,139,0),point(35.002,139,30),point(35.004,139,60)];
  const plan=planJourneyMap(route)!;
  const withOutlier=planJourneyMap([...route,{...point(43,145,180),accuracy_m:6}])!;
  assert.equal(withOutlier.areaKey,plan.areaKey);
  assert.deepEqual(withOutlier.points,plan.points);
});

test("returns no raster plan when approved route spans beyond the coarsest supported block", () => {
  const rows=[point(35,-100,0),point(35.001,-100,30),
    {...point(35.002,100,600),accuracy_m:6},{...point(35.003,100,630),accuracy_m:6}];
  assert.equal(planJourneyMap(rows),null);
});

test("fetches only four planned tiles and emits a 512px merged PNG", async () => {
  const plan=planJourneyMap([point(35,139,0)])!;
  const colors=[[240,10,20],[10,240,20],[10,20,240],[240,240,10]];
  const images=await Promise.all(colors.map(c=>tile(c[0]!,c[1]!,c[2]!))); const urls:string[]=[];
  const png=await fetchJourneyMapPng(plan,(async input=>{urls.push(String(input));return new Response(images[urls.length-1],{status:200});}) as typeof fetch);
  assert.equal(urls.length,4);assert.ok(urls.every(u=>u.startsWith("https://cyberjapandata.gsi.go.jp/xyz/pale/")));
  assert.ok(png.length<=524288);assert.deepEqual([...png.slice(0,8)],[137,80,78,71,13,10,26,10]);
  assert.equal(new DataView(png.buffer,png.byteOffset).getUint32(16),512);
  assert.equal(new DataView(png.buffer,png.byteOffset).getUint32(20),512);
});
