import { z } from 'zod';
import {
  NormalizedMetricSchema,
  type NormalizedMetric,
} from '@pixovue/contracts';
import { changePct } from '@pixovue/domain';

const iso = z.string().datetime({ offset: true });
const weatherSchema = z.object({
  current: z.object({
    time: iso,
    temperature_2m: z.number(),
    relative_humidity_2m: z.number().min(0).max(100),
    weather_code: z.number().int(),
  }),
  daily: z.object({
    time: z.array(z.string()),
    temperature_2m_max: z.array(z.number()),
    temperature_2m_min: z.array(z.number()),
    sunrise: z.array(iso),
    sunset: z.array(iso),
    precipitation_probability_max: z.array(z.number().min(0).max(100)),
  }),
});
const aqiSchema = z.object({
  current: z.object({
    time: iso,
    us_aqi: z.number().int().min(0),
    pm2_5: z.number().min(0),
  }),
});
const eodhdSchema = z.object({
  timestamp: z.number().int().optional(),
  date: z.string().optional(),
  close: z.number().finite(),
  previousClose: z.number().finite().optional(),
  currency: z.string().optional(),
});
const fredSchema = z.object({
  observations: z.array(z.object({ date: z.string(), value: z.string() })),
});
const coinSchema = z.record(
  z.string(),
  z.object({
    jpy: z.number().finite(),
    jpy_24h_change: z.number().finite().optional(),
    last_updated_at: z.number().int().optional(),
  }),
);

export function normalizeOpenMeteoWeather(
  input: unknown,
  fetchedAt: string,
): NormalizedMetric[] {
  const data = weatherSchema.parse(input);
  const c = data.current;
  const i = 0;
  const base = {
    source: 'open-meteo-weather',
    fetchedAt,
    observedAt: c.time,
    quality: 'ok' as const,
    estimate: false,
    expectedAt: c.time,
  };
  return [
    {
      ...base,
      id: 'weather.current',
      value: c.temperature_2m,
      unit: 'C',
      extra: {
        weatherCode: c.weather_code,
        humidityPct: c.relative_humidity_2m,
      },
    },
    {
      ...base,
      id: 'weather.range',
      value: `${data.daily.temperature_2m_max[i]}H/${data.daily.temperature_2m_min[i]}L`,
      unit: 'C',
      dataDate: data.daily.time[i],
    },
    {
      ...base,
      id: 'weather.rain',
      value: data.daily.precipitation_probability_max[i],
      unit: '%',
      dataDate: data.daily.time[i],
    },
    {
      ...base,
      id: 'weather.sun',
      value: data.daily.sunset[i],
      unit: 'local-time',
      dataDate: data.daily.time[i],
    },
  ].map(metric);
}
export function normalizeOpenMeteoAqi(
  input: unknown,
  fetchedAt: string,
): NormalizedMetric[] {
  const d = aqiSchema.parse(input);
  return [
    metric({
      id: 'weather.aqi',
      value: d.current.us_aqi,
      unit: 'US AQI',
      source: 'open-meteo-aqi',
      observedAt: d.current.time,
      fetchedAt,
      quality: 'ok',
      estimate: true,
      extra: { pm25: d.current.pm2_5 },
    }),
  ];
}
export function normalizeEodhdQuote(
  id: string,
  input: unknown,
  expectedSession: string,
  priorSession: string,
  fetchedAt: string,
): NormalizedMetric {
  const q = eodhdSchema.parse(input);
  const observedAt = q.timestamp
    ? new Date(q.timestamp * 1000).toISOString()
    : null;
  const pct = changePct(
    q.close,
    q.previousClose ?? NaN,
    expectedSession,
    priorSession,
  );
  return metric({
    id,
    value: q.close,
    unit: q.currency ?? 'unknown',
    source: 'eodhd',
    observedAt,
    fetchedAt,
    dataDate: q.date,
    sessionId: expectedSession,
    sessionStatus: 'unknown',
    previousClose: q.previousClose,
    delta: pct === null ? null : q.close - (q.previousClose as number),
    changePct: pct,
    quality: 'delayed',
    estimate: false,
    extra: { quoteType: 'live-delayed' },
  });
}
export function normalizeFred(
  input: unknown,
  seriesId: 'DGS2' | 'DGS10',
  fetchedAt: string,
): NormalizedMetric {
  const d = fredSchema.parse(input);
  const row = [...d.observations]
    .reverse()
    .find((x) => x.value !== '.' && Number.isFinite(Number(x.value)));
  return metric({
    id: seriesId === 'DGS2' ? 'yield.us2y' : 'yield.us10y',
    value: row ? Number(row.value) : null,
    unit: '%',
    source: 'fred',
    observedAt: null,
    fetchedAt,
    dataDate: row?.date,
    quality: row ? 'closed' : 'unavailable',
    estimate: false,
    extra: { frequency: 'daily' },
  });
}
export function normalizeCoinGecko(
  input: unknown,
  fetchedAt: string,
): NormalizedMetric[] {
  const d = coinSchema.parse(input);
  return (['bitcoin', 'ethereum'] as const).map((coin, index) => {
    const q = d[coin];
    return metric({
      id: index ? 'crypto.eth' : 'crypto.btc',
      value: q?.jpy ?? null,
      unit: 'JPY',
      source: 'coingecko',
      observedAt: q?.last_updated_at
        ? new Date(q.last_updated_at * 1000).toISOString()
        : null,
      fetchedAt,
      quality: q ? 'ok' : 'unavailable',
      estimate: false,
      changePct: q?.jpy_24h_change ?? null,
      extra: { aggregate: true },
    });
  });
}
function metric(input: unknown): NormalizedMetric {
  return NormalizedMetricSchema.parse(input);
}
