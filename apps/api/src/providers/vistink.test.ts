import { describe, expect, it, vi } from 'vitest';
import {
  fetchVistinkLocation,
  normalizeVistinkLocation,
  VISTINK_LOCATION_URL,
} from './vistink.js';
import {
  providerAvailable,
  resolveWeatherLocation,
  vistinkLimits,
} from './policy.js';
import type { D1Database } from '@cloudflare/workers-types';
import type { Config } from '@pixovue/contracts';

const now = new Date('2026-12-19T00:00:00Z');
const sample = {
  latitude: 35.681236,
  longitude: 139.767125,
  label: 'Tokyo',
  observedAt: '2026-12-18T23:59:00Z',
};
const token = 'A'.repeat(43);
const config = {
  timezone: 'Asia/Tokyo',
  location: {
    source: 'vistink',
    override: false,
    fallback: { lat: 34.7, lon: 135.5, label: 'Manual' },
  },
} as Config;

function mockDb(enabled: number, record: unknown = sample): D1Database {
  return {
    prepare: (sql: string) => ({
      first: async () =>
        sql.includes('SELECT enabled')
          ? { enabled }
          : enabled
            ? {
                json: JSON.stringify({
                  lat: (record as typeof sample).latitude,
                  lon: (record as typeof sample).longitude,
                  label: (record as typeof sample).label,
                  timezone: 'Asia/Tokyo',
                  updatedAt: (record as typeof sample).observedAt,
                  locationId: '35.681:139.767',
                }),
              }
            : null,
    }),
  } as unknown as D1Database;
}

describe('Vistink location adapter', () => {
  it('normalizes and rounds coordinates to three decimals', () => {
    expect(normalizeVistinkLocation(sample, now)).toMatchObject({
      lat: 35.681,
      lon: 139.767,
      label: 'Tokyo',
      timezone: 'Asia/Tokyo',
    });
  });

  it('fetches only the exact endpoint with bearer auth and rejects redirects', async () => {
    const fetcher = vi.fn<typeof fetch>(
      async () => new Response(JSON.stringify(sample), { status: 200 }),
    );
    await expect(
      fetchVistinkLocation({ VISTINK_LOCATION_READ_TOKEN: token }, now, {
        fetcher,
      }),
    ).resolves.toMatchObject({ lat: 35.681 });
    expect(fetcher.mock.calls[0][0]).toBe(VISTINK_LOCATION_URL);
    expect(fetcher.mock.calls[0][1]).toMatchObject({
      redirect: 'manual',
      headers: { Authorization: `Bearer ${token}` },
    });
    const redirect = vi.fn<typeof fetch>(
      async () => new Response(null, { status: 302 }),
    );
    await expect(
      fetchVistinkLocation({ VISTINK_LOCATION_READ_TOKEN: token }, now, {
        fetcher: redirect,
      }),
    ).rejects.toThrow('redirect rejected');
  });

  it('rejects wrong URL, missing secret and oversized response before parsing', async () => {
    const fetcher = vi.fn<typeof fetch>();
    await expect(
      fetchVistinkLocation(
        {
          VISTINK_LOCATION_READ_TOKEN: token,
          VISTINK_LOCATION_URL: 'https://evil.test/v1/location',
        },
        now,
        { fetcher },
      ),
    ).rejects.toThrow('URL is not allowed');
    await expect(fetchVistinkLocation({}, now, { fetcher })).rejects.toThrow(
      'not configured',
    );
    const huge = vi.fn<typeof fetch>(
      async () => new Response('x'.repeat(4097)),
    );
    await expect(
      fetchVistinkLocation({ VISTINK_LOCATION_READ_TOKEN: token }, now, {
        fetcher: huge,
      }),
    ).rejects.toThrow('too large');
    expect(fetcher).not.toHaveBeenCalled();
  });

  it('enables collection only for configured read token and fixed URL', () => {
    expect(vistinkLimits['vistink-location']).toEqual({
      intervalSec: 900,
      dailyQuota: 96,
    });
    expect(
      providerAvailable(
        { VISTINK_LOCATION_READ_TOKEN: token },
        'vistink-location',
      ),
    ).toBe(true);
    expect(
      providerAvailable(
        { VISTINK_LOCATION_READ_TOKEN: 'bad' },
        'vistink-location',
      ),
    ).toBe(false);
    expect(
      providerAvailable(
        {
          VISTINK_LOCATION_READ_TOKEN: token,
          VISTINK_LOCATION_URL: 'https://evil.test/',
        },
        'vistink-location',
      ),
    ).toBe(false);
    expect(
      providerAvailable(
        { FIXTURE_MODE: 'true', VISTINK_LOCATION_READ_TOKEN: token },
        'vistink-location',
      ),
    ).toBe(false);
  });

  it('uses fresh Vistink, stale cache, then manual fallback, and ignores disabled cache', async () => {
    const env = { VISTINK_LOCATION_READ_TOKEN: token };
    const fresh = await resolveWeatherLocation(mockDb(1), config, env, now);
    expect(fresh).toMatchObject({
      quality: 'vistink',
      location: { lat: 35.681, lon: 139.767 },
      label: 'Tokyo',
    });
    const oldSample = { ...sample, observedAt: '2026-12-18T12:00:00Z' };
    const stale = await resolveWeatherLocation(
      mockDb(1, oldSample),
      config,
      env,
      now,
    );
    expect(stale.quality).toBe('stale');
    const manual = await resolveWeatherLocation(mockDb(0), config, env, now);
    expect(manual).toMatchObject({
      quality: 'manual',
      location: { lat: 34.7, lon: 135.5 },
      label: 'Manual',
    });
    const override = await resolveWeatherLocation(
      mockDb(1),
      { ...config, location: { ...config.location, override: true } },
      env,
      now,
    );
    expect(override.quality).toBe('manual');
  });
});
