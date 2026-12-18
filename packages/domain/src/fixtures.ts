import type { Metric } from './format';

const fixtureValues: Record<string, [number | string | null, string, number?]> =
  {
    'clock.local': ['22:18', ''],
    'clock.world': ['NY 08:18', ''],
    'weather.current': [12.4, 'C'],
    'weather.range': ['14 / 5C', ''],
    'weather.rain': [20, '%'],
    'weather.sun': ['16:31', ''],
    'weather.aqi': [38, ''],
    'weather.warning': [null, ''],
    'indoor.temp': ['23C 42%', ''],
    'indoor.co2': [685, 'ppm'],
    'fx.usdjpy': [156.82, 'JPY'],
    'fx.eurjpy': [171.23, 'JPY'],
    'index.n225': [39752, 'pt', 1.28],
    'index.topix': [2897, 'pt', 0.65],
    'index.spx': [6024, 'pt', 0.24],
    'index.nasdaq': [19872, 'pt', -0.48],
    'index.sox': [5214, 'pt', -1.5],
    'index.dji': [43740, 'pt', 0.17],
    'sentiment.vix': [18.2, ''],
    'sentiment.feargreed': [null, ''],
    'commodity.gold': [2750, 'USD'],
    'commodity.silver': [31.2, 'USD'],
    'commodity.wti': [71.6, 'USD'],
    'yield.us2y': [4.25, '%'],
    'yield.us10y': [4.38, '%'],
    'crypto.btc': [15200000, 'JPY'],
    'crypto.eth': [540000, 'JPY'],
    'event.macro': [null, ''],
    'session.jp': ['CLOSED', ''],
    'session.us': ['OPEN 2H', ''],
    'sifto.cost.today': [2480000, 'microUSD'],
    'sifto.cost.month': [28160000, 'microUSD'],
    'sifto.budget.day': [null, '%'],
    'sifto.budget.month': [null, '%'],
    'sifto.activity': [628, ''],
    'sifto.eval': [92.8, '%'],
    'cf.cost': [5820000, 'microUSD'],
    'cf.d1.read': [2100000000, 'rows'],
    'cf.d1.write': [1250000, 'rows'],
  };
export function createFixtureMetrics(now = new Date()): Metric[] {
  const freshUntil = new Date(now.getTime() + 900000).toISOString();
  const expiresAt = new Date(now.getTime() + 3600000).toISOString();
  const today = new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(now);
  return Object.entries(fixtureValues).map(
    ([id, [value, unit, changePct]]) => ({
      id,
      value,
      unit,
      source: 'fixture',
      ...(id === 'sifto.cost.today'
        ? { periodKey: today }
        : id === 'sifto.cost.month' || id === 'cf.cost'
          ? { periodKey: today.slice(0, 7) }
          : {}),
      quality: value === null ? 'unavailable' : 'ok',
      estimate: id === 'cf.cost',
      freshUntil,
      expiresAt,
      observedAt: now.toISOString(),
      fetchedAt: now.toISOString(),
      ...(changePct !== undefined ? { changePct } : {}),
    }),
  );
}
