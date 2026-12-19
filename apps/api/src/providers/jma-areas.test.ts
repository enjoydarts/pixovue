import { describe, expect, it } from 'vitest';
import { resolveJmaAreaCode } from './jma-areas.js';

type Ring = [number, number][];

function rectangle(
  minLon: number,
  minLat: number,
  maxLon: number,
  maxLat: number,
): Ring {
  return [
    [minLon, minLat],
    [maxLon, minLat],
    [maxLon, maxLat],
    [minLon, maxLat],
    [minLon, minLat],
  ];
}

function feature(code: string | null, polygons: Ring[][]) {
  const points = polygons.flat(2);
  return {
    code,
    bbox: [
      Math.min(...points.map(([x]) => x)),
      Math.min(...points.map(([, y]) => y)),
      Math.max(...points.map(([x]) => x)),
      Math.max(...points.map(([, y]) => y)),
    ],
    polygons,
  };
}

function tile(areas: ReturnType<typeof feature>[]) {
  return JSON.stringify({
    manifest: { generation: { positionUncertaintyDegrees: 0.002 } },
    tile: { key: 'N34E138' },
    areas,
  });
}

function kv(body: string | null) {
  const keys: string[] = [];
  return {
    keys,
    get: async (key: string) => {
      keys.push(key);
      return body;
    },
  };
}

describe('resolveJmaAreaCode', () => {
  it('resolves a unique interior, supports multipolygons and excludes holes', async () => {
    const landWithHole = feature('1310300', [
      [
        rectangle(139.7, 35.6, 139.72, 35.62),
        rectangle(139.708, 35.608, 139.712, 35.612),
      ],
    ]);
    const multi = feature('1310200', [
      [rectangle(139.74, 35.6, 139.76, 35.62)],
      [rectangle(139.8, 35.6, 139.82, 35.62)],
    ]);
    const store = kv(tile([landWithHole, multi]));
    await expect(resolveJmaAreaCode(store, 35.604, 139.704)).resolves.toBe(
      '1310300',
    );
    await expect(resolveJmaAreaCode(store, 35.61, 139.71)).resolves.toBeNull();
    await expect(resolveJmaAreaCode(store, 35.61, 139.81)).resolves.toBe(
      '1310200',
    );
    expect(store.keys[0]).toBe('jma-area:v20261202:N34E138');
  });

  it('returns unknown close to a boundary within the coordinate uncertainty buffer', async () => {
    const store = kv(
      tile([feature('1310300', [[rectangle(139.7, 35.6, 139.72, 35.62)]])]),
    );
    await expect(
      resolveJmaAreaCode(store, 35.61, 139.7019),
    ).resolves.toBeNull();
    await expect(resolveJmaAreaCode(store, 35.61, 139.704)).resolves.toBe(
      '1310300',
    );
  });

  it('returns unknown for overlapping areas, code-less source polygons, and sea points', async () => {
    const overlap = tile([
      feature('1310300', [[rectangle(139.7, 35.6, 139.72, 35.62)]]),
      feature('1310200', [[rectangle(139.71, 35.61, 139.73, 35.63)]]),
    ]);
    await expect(
      resolveJmaAreaCode(kv(overlap), 35.615, 139.715),
    ).resolves.toBeNull();

    const codeLess = kv(
      tile([feature(null, [[rectangle(139.74, 35.6, 139.76, 35.62)]])]),
    );
    await expect(
      resolveJmaAreaCode(codeLess, 35.61, 139.75),
    ).resolves.toBeNull();

    const sea = kv(
      tile([feature('1310300', [[rectangle(139.7, 35.6, 139.72, 35.62)]])]),
    );
    await expect(resolveJmaAreaCode(sea, 35.8, 139.8)).resolves.toBeNull();
  });

  it('fails closed for malformed data, missing keys, and invalid coordinates', async () => {
    await expect(resolveJmaAreaCode(kv(null), 35.6, 139.7)).resolves.toBeNull();
    await expect(resolveJmaAreaCode(kv('{'), 35.6, 139.7)).resolves.toBeNull();
    await expect(
      resolveJmaAreaCode(kv(tile([])), Number.NaN, 139.7),
    ).resolves.toBeNull();
  });
});
