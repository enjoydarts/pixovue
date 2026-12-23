import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const routeRegistry = JSON.parse(readFileSync(new URL('../src/providers/data/railway-registry.json', import.meta.url), 'utf8'));
const stationRegistry = JSON.parse(readFileSync(new URL('../src/providers/data/railway-stations.json', import.meta.url), 'utf8'));

test('public railway geography has consistent nationwide route and prefecture identities', () => {
  const registry = routeRegistry.staticRegistry;
  const routes = registry.routes as Array<{ canonicalRouteId: string; categoryCode: string; prefectureCodes: string[] }>;
  assert.equal(routes.length, registry.routeCount);
  assert.equal(new Set(routes.map(route => route.canonicalRouteId)).size, routes.length);
  assert.equal(routes.filter(route => route.prefectureCodes.length > 1).length, registry.crossPrefectureRouteCount);
  assert.equal(routeRegistry.coverage.length, 47);
  for (const [index, row] of routeRegistry.coverage.entries()) {
    assert.equal(row.prefectureCode, String(index + 1).padStart(2, '0'));
    assert.equal(row.routeCount, routes.filter(route => route.prefectureCodes.includes(row.prefectureCode)).length);
    assert.equal(row.liveSupported, 0);
    assert.equal(row.liveFresh, 0);
    assert.equal(row.status, 'out_of_coverage');
  }
  assert.ok(routes.every(route => route.prefectureCodes.length > 0 && route.categoryCode !== '17'));
});

test('station master preserves route-specific identities and indexes every station exactly once', () => {
  const stations = stationRegistry.stations as Array<{ id: string; routeId: string; name: string; lat: number; lon: number }>;
  const routeIds = new Set(routeRegistry.staticRegistry.routes.map((route: { canonicalRouteId: string }) => route.canonicalRouteId));
  const stationIds = new Map(stations.map(station => [station.id, station]));
  assert.equal(stations.length, stationRegistry.stationCount);
  assert.equal(stationIds.size, stations.length);
  assert.ok(stationRegistry.sourceStationFeatureCount >= stations.length);
  assert.ok(stations.every(station => station.name.length > 0 && routeIds.has(station.routeId) && Number.isFinite(station.lat) && Number.isFinite(station.lon)));
  const seen = new Set<string>();
  for (const [cell, ids] of Object.entries(stationRegistry.cellIndex) as Array<[string, string[]]>) {
    for (const id of ids) {
      const station = stationIds.get(id);
      assert.ok(station);
      assert.equal(cell, `${Math.floor(station.lat * 10)}:${Math.floor(station.lon * 10)}`);
      assert.ok(!seen.has(id));
      seen.add(id);
    }
  }
  assert.equal(seen.size, stations.length);
  assert.equal(stationRegistry.sourceSha256, routeRegistry.staticRegistry.sourceSha256.n02Zip);
});
