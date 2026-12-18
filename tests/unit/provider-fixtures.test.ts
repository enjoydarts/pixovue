import { describe, expect, it } from 'vitest';
import {
  normalizeCoinGecko,
  normalizeEodhdQuote,
  normalizeFred,
  normalizeOpenMeteoAqi,
  normalizeOpenMeteoWeather,
} from '../../apps/api/src/providers/official-fixtures';

const fetched = '2026-12-18T13:00:00Z';
describe('official provider fixture adapters', () => {
  it('keeps legitimate zero forecast probability', () => {
    const values = normalizeOpenMeteoWeather(
      {
        current: {
          time: fetched,
          temperature_2m: 0,
          relative_humidity_2m: 50,
          weather_code: 0,
        },
        daily: {
          time: ['2026-12-18'],
          temperature_2m_max: [4],
          temperature_2m_min: [-1],
          sunrise: ['2026-12-18T06:00:00Z'],
          sunset: ['2026-12-18T17:00:00Z'],
          precipitation_probability_max: [0],
        },
      },
      fetched,
    );
    expect(values.find((x) => x.id === 'weather.rain')?.value).toBe(0);
  });
  it('normalizes AQI model values with observed time', () => {
    expect(
      normalizeOpenMeteoAqi(
        { current: { time: fetched, us_aqi: 0, pm2_5: 0 } },
        fetched,
      )[0]?.observedAt,
    ).toBe(fetched);
  });
  it('does not calculate market change if sessions differ', () => {
    expect(
      normalizeEodhdQuote(
        'index.n225',
        { close: 100, previousClose: 90, timestamp: 1797600000 },
        '2026-12-18',
        '2026-12-17',
        fetched,
      ).changePct,
    ).toBeNull();
  });
  it('treats FRED dot values as missing and preserves observation date', () => {
    const result = normalizeFred(
      {
        observations: [
          { date: '2026-12-17', value: '4.12' },
          { date: '2026-12-18', value: '.' },
        ],
      },
      'DGS10',
      fetched,
    );
    expect(result.value).toBe(4.12);
    expect(result.dataDate).toBe('2026-12-17');
    expect(result.observedAt).toBeNull();
  });
  it('keeps a zero cryptocurrency quote valid', () => {
    expect(
      normalizeCoinGecko(
        {
          bitcoin: { jpy: 0, jpy_24h_change: 0, last_updated_at: 1797600000 },
          ethereum: { jpy: 1 },
        },
        fetched,
      )[0]?.value,
    ).toBe(0);
  });
});

import { normalizeSiftoUsage } from '../../apps/api/src/providers/sifto';
describe('Sifto public usage summary estimate', () => {
  it('keeps JST daily/month totals and a selected pricing basis separate', () => {
    const sample = (date: string, amount: number, basis = 'estimate') => ({
      date_jst: date,
      provider: 'fixture-provider',
      purpose: 'classify',
      pricing_source: basis,
      estimated_cost_usd: amount,
      calls: 1,
    });
    const metrics = normalizeSiftoUsage(
      [
        sample('2026-12-17', 1),
        sample('2026-12-18', 0.25),
        sample('2026-12-18', 3, 'credit'),
        sample('2026-11-30', 4),
      ],
      '2026-12-18T01:00:00Z',
      'estimate',
    );
    expect(metrics[0].value).toBe(250000);
    expect(metrics[1].value).toBe(1250000);
    expect(metrics[0].estimate).toBe(true);
    expect(metrics[0].periodKey).toBe('2026-12-18');
    expect(metrics[0].observedAt).toBeNull();
  });
});

import { normalizeVistinkLocation } from '../../apps/api/src/providers/vistink';
import { resolveLocation } from '@pixovue/domain';
describe('Vistink read endpoint fixture', () => {
  const now = new Date('2026-12-18T13:00:00Z');
  const response = {
    latitude: 0,
    longitude: 0,
    label: null,
    observedAt: '2026-12-18T12:30:00Z',
  };
  it('preserves zero coordinates and observation timestamp', () => {
    const location = normalizeVistinkLocation(response, now);
    expect(location.lat).toBe(0);
    expect(resolveLocation(location, null, null, now.getTime()).quality).toBe(
      'vistink',
    );
    expect(
      resolveLocation(location, null, null, now.getTime() + 2 * 3600000)
        .quality,
    ).toBe('stale');
    expect(
      resolveLocation(location, null, null, now.getTime() + 25 * 3600000)
        .quality,
    ).toBe('unavailable');
  });
});
