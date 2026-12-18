import { describe, expect, it, vi } from 'vitest';
import { fetchOpenMeteo } from './open-meteo.js';

const now = new Date('2026-12-18T16:00:00.000Z');
const location = { lat: 52.512604, lon: 13.419517, timezone: 'Asia/Tokyo' };

const weatherSample = {
  latitude: 52.512604,
  longitude: 13.419517,
  utc_offset_seconds: 32400,
  timezone: 'Asia/Tokyo',
  current_units: {
    time: 'unixtime',
    interval: 'seconds',
    temperature_2m: '°C',
    relative_humidity_2m: '%',
    weather_code: 'wmo code',
  },
  current: {
    time: 1797608700,
    interval: 900,
    temperature_2m: 4.6,
    relative_humidity_2m: 80,
    weather_code: 3,
  },
  daily_units: {
    time: 'unixtime',
    temperature_2m_max: '°C',
    temperature_2m_min: '°C',
    precipitation_probability_max: '%',
    sunrise: 'unixtime',
    sunset: 'unixtime',
  },
  daily: {
    time: [1797606000],
    temperature_2m_max: [7.4],
    temperature_2m_min: [3.2],
    precipitation_probability_max: [55],
    sunrise: [1797664412],
    sunset: [1797691992],
  },
};

const aqiSample = {
  latitude: 52.5,
  longitude: 13.400002,
  utc_offset_seconds: 32400,
  timezone: 'Asia/Tokyo',
  current_units: {
    time: 'unixtime',
    interval: 'seconds',
    us_aqi: 'USAQI',
    pm2_5: 'μg/m³',
  },
  current: {
    time: 1797606000,
    interval: 3600,
    us_aqi: 66,
    pm2_5: 20,
  },
};

function mockFetch(body: unknown) {
  const fetcher = vi.fn<typeof fetch>(
    async () =>
      new Response(JSON.stringify(body), {
        status: 200,
        headers: { 'content-type': 'application/json' },
      }),
  );
  return fetcher;
}

describe('fetchOpenMeteo', () => {
  it('normalizes the public forecast sample with UTC observations and local daily dates', async () => {
    const fetcher = mockFetch(weatherSample);
    const metrics = await fetchOpenMeteo('open-meteo-weather', location, now, {
      fetcher,
    });

    expect(fetcher).toHaveBeenCalledTimes(1);
    const request = new URL(String(fetcher.mock.calls[0][0]));
    expect(request.origin).toBe('https://api.open-meteo.com');
    expect(request.searchParams.get('timeformat')).toBe('unixtime');
    expect(metrics.map(({ id }) => id)).toEqual([
      'weather.current',
      'weather.range',
      'weather.rain',
      'weather.sun',
    ]);
    expect(metrics[0]).toMatchObject({
      value: 4.6,
      observedAt: '2026-12-18T15:45:00.000Z',
      quality: 'ok',
      estimate: true,
      freshUntil: '2026-12-18T16:30:00.000Z',
      expiresAt: '2026-12-18T18:45:00.000Z',
    });
    expect(metrics[1]).toMatchObject({
      value: '7.4H/3.2L',
      observedAt: null,
      dataDate: '2026-12-19',
    });
    expect(metrics[2].value).toBe(55);
    expect(metrics[3].value).toBe('23:53');
  });

  it('normalizes outdoor AQI and applies its freshness window and attribution', async () => {
    const fetcher = mockFetch(aqiSample);
    const metrics = await fetchOpenMeteo('open-meteo-aqi', location, now, {
      fetcher,
    });

    expect(fetcher).toHaveBeenCalledTimes(1);
    const request = new URL(String(fetcher.mock.calls[0][0]));
    expect(request.origin).toBe('https://air-quality-api.open-meteo.com');
    expect(request.searchParams.get('current')).toBe('us_aqi,pm2_5');
    expect(metrics[0]).toMatchObject({
      id: 'weather.aqi',
      value: 66,
      unit: 'US AQI',
      observedAt: '2026-12-18T15:00:00.000Z',
      quality: 'ok',
      estimate: true,
      freshUntil: '2026-12-18T16:30:00.000Z',
      expiresAt: '2026-12-18T21:00:00.000Z',
      extra: {
        pm25: 20,
        attribution:
          'Open-Meteo; Copernicus Atmosphere Monitoring Service (CAMS)',
      },
    });
  });

  it('uses the next-hour precipitation probability including zero', async () => {
    const nextHour = Math.floor(now.getTime() / 3600000 + 1) * 3600;
    const fetcher = mockFetch({
      ...weatherSample,
      hourly: { time: [nextHour], precipitation_probability: [0] },
    });
    const metrics = await fetchOpenMeteo('open-meteo-weather', location, now, {
      fetcher,
    });
    expect(
      metrics.find((metric) => metric.id === 'weather.rain'),
    ).toMatchObject({ value: 0, extra: { rainWindow: 'next-hour' } });
  });

  it('rejects out-of-range coordinates before making a request', async () => {
    const fetcher = mockFetch(weatherSample);
    await expect(
      fetchOpenMeteo('open-meteo-weather', { ...location, lat: 91 }, now, {
        fetcher,
      }),
    ).rejects.toThrow();
    expect(fetcher).not.toHaveBeenCalled();
  });
});
