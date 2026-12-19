import type { Config, FeedPage } from '@pixovue/contracts';
import { weatherIcon } from './weather.js';
export interface Metric {
  id: string;
  value: number | string | null;
  unit: string;
  quality: FeedPage['quality'];
  estimate: boolean;
  freshUntil: string;
  expiresAt: string;
  changePct?: number | null;
  observedAt?: string | null;
  source?: string;
  fetchedAt?: string;
  sessionStatus?: string;
  dataDate?: string;
  periodKey?: string;
  extra?: Record<string, unknown>;
}
const palette = {
  text: '#F0F4F8',
  up: '#33DD88',
  down: '#FF5566',
  warning: '#F5B942',
  stale: '#777777',
};
const labels: Record<string, string> = {
  'clock.local': 'TIME',
  'clock.world': 'WORLD',
  'weather.current': 'WEATHER',
  'weather.range': 'HI / LO',
  'weather.rain': 'RAIN',
  'weather.sun': 'SUNSET',
  'weather.aqi': 'US AQI',
  'weather.warning': 'ALERT',
  'indoor.temp': 'ROOM',
  'indoor.co2': 'CO2',
  'fx.usdjpy': 'USDJPY',
  'fx.eurjpy': 'EURJPY',
  'index.n225': 'N225',
  'index.topix': 'TOPIX',
  'index.spx': 'SPX',
  'index.nasdaq': 'NASDAQ',
  'index.sox': 'SOX',
  'index.dji': 'DOW',
  'sentiment.vix': 'VIX',
  'sentiment.feargreed': 'F&G',
  'commodity.gold': 'GOLD',
  'commodity.silver': 'SILVER',
  'commodity.wti': 'WTI',
  'yield.us2y': 'US2Y',
  'yield.us10y': 'US10Y',
  'crypto.btc': 'BTCJPY',
  'crypto.eth': 'ETHJPY',
  'event.macro': 'MACRO',
  'session.jp': 'JPX',
  'session.us': 'NYSE',
  'sifto.cost.today': 'SIFTO TD',
  'sifto.cost.month': 'SIFTO MO',
  'sifto.budget.day': 'BUDGET D',
  'sifto.budget.month': 'BUDGET M',
  'sifto.activity': 'DONE',
  'sifto.eval': 'EVAL',
  'cf.cost': 'CF EST',
  'cf.d1.read': 'D1 READ',
  'cf.d1.write': 'D1 WRITE',
};
export function formatPages(
  metrics: Metric[],
  ids: string[],
  durationSec = 5,
  now = new Date(),
  config?: Pick<Config, 'cards' | 'display' | 'budgets'>,
): FeedPage[] {
  const byId = new Map(metrics.map((metric) => [metric.id, metric]));
  if (config) {
    const today = new Intl.DateTimeFormat('en-CA', {
      timeZone: 'Asia/Tokyo',
      year: 'numeric',
      month: '2-digit',
      day: '2-digit',
    }).format(now);
    for (const [id, costId, budget, period] of [
      [
        'sifto.budget.day',
        'sifto.cost.today',
        config.budgets.siftoDailyMicros,
        today,
      ],
      [
        'sifto.budget.month',
        'sifto.cost.month',
        config.budgets.siftoMonthlyMicros,
        today.slice(0, 7),
      ],
    ] as const) {
      const cost = byId.get(costId);
      if (
        cost &&
        typeof cost.value === 'number' &&
        budget !== null &&
        budget > 0 &&
        cost.periodKey === period
      ) {
        byId.set(id, {
          ...cost,
          id,
          value: (cost.value / budget) * 100,
          unit: '%',
        });
      }
    }
  }
  return ids.map((id) => {
    const m = byId.get(id) ?? {
      id,
      value: null,
      unit: '',
      quality: 'unavailable' as const,
      estimate: false,
      freshUntil: now.toISOString(),
      expiresAt: new Date(now.getTime() + 60000).toISOString(),
    };
    const card = config?.cards[id as keyof Config['cards']];
    const displayChange = card?.display
      ? card.display === 'change'
      : m.changePct !== undefined;
    const expired = Date.parse(m.expiresAt) <= now.getTime();
    const quality =
      id === 'clock.local'
        ? 'ok'
        : expired
          ? 'unavailable'
          : Date.parse(m.freshUntil) <= now.getTime() &&
              m.quality !== 'unavailable'
            ? 'stale'
            : m.quality;
    const value =
      id === 'clock.local'
        ? new Intl.DateTimeFormat('en-GB', {
            timeZone: 'Asia/Tokyo',
            hour: '2-digit',
            minute: '2-digit',
            hour12: false,
          }).format(now)
        : expired || m.value === null
          ? '--'
          : formatValue(m, displayChange);
    const change = m.changePct;
    const code =
      id === 'weather.current' &&
      quality !== 'unavailable' &&
      typeof m.extra?.weatherCode === 'number'
        ? m.extra.weatherCode
        : null;
    const weather = code === null ? null : weatherIcon(code);
    const weatherLabel =
      code === null
        ? null
        : [71, 73, 75, 77, 85, 86].includes(code)
          ? 'SNOW'
          : [95, 96, 99].includes(code)
            ? 'THUNDER'
            : [45, 48].includes(code)
              ? 'FOG'
              : weather === 'sun'
                ? 'SUNNY'
                : weather === 'rain'
                  ? 'RAIN'
                  : 'CLOUDY';
    const color =
      quality === 'stale'
        ? palette.stale
        : quality === 'unavailable'
          ? palette.warning
          : change === undefined
            ? palette.text
            : change === null
              ? palette.warning
              : change >= 0
                ? (config?.display.positiveColor ?? palette.up)
                : (config?.display.negativeColor ?? palette.down);
    return {
      id,
      label: weatherLabel ?? metricDisplayLabel(id, m),
      value,
      color,
      quality,
      estimate: m.estimate,
      freshUntil: m.freshUntil,
      expiresAt: m.expiresAt,
      durationSec: card?.durationSec ?? durationSec,
      icon:
        weather ??
        (change === undefined || change === null
          ? 'none'
          : change >= 0
            ? 'up'
            : 'down'),
    };
  });
}
function metricDisplayLabel(id: string, metric: Metric): string {
  if (id === 'weather.rain' && metric.source === 'open-meteo-weather')
    return metric.extra?.rainWindow === 'next-hour' ? 'RAIN 1H' : 'RAIN DAY';
  if (metric.extra?.priceType === 'daily spot' && id === 'commodity.wti')
    return 'WTI DAY';
  if (metric.extra?.priceType === 'EOD' && id === 'commodity.gold')
    return 'GOLD EOD';
  if (metric.extra?.priceType === 'EOD' && id === 'commodity.silver')
    return 'SILV EOD';
  if (metric.source === 'bitbank' && id === 'crypto.btc') return 'BTC BB';
  if (metric.source === 'bitbank' && id === 'crypto.eth') return 'ETH BB';
  if (
    metric.source === 'US Treasury Daily Treasury Par Yield Curve Rates' &&
    id === 'yield.us2y'
  )
    return 'US2Y DAY';
  if (
    metric.source === 'US Treasury Daily Treasury Par Yield Curve Rates' &&
    id === 'yield.us10y'
  )
    return 'US10Y DAY';
  if (metric.source === 'J-Quants TOPIX (daily close)' && id === 'index.topix')
    return 'TOPIX DAY';
  if (metric.extra?.schedule === 'regular-hours' && id === 'session.jp')
    return 'JPX REG';
  if (metric.extra?.schedule === 'regular-hours' && id === 'session.us')
    return 'NYSE REG';
  if (
    metric.extra?.coverage === 'metered-usage-partial-month' &&
    id === 'cf.cost'
  )
    return 'CF MTD PART';
  if (metric.extra?.coverage === 'metered-usage-only' && id === 'cf.cost')
    return 'CF METER';
  if (metric.extra?.evalStage === 'faithfulness' && id === 'sifto.eval')
    return 'FTH ACC';
  return labels[id] ?? id.slice(0, 12).toUpperCase();
}

function formatValue(m: Metric, displayChange: boolean): string {
  if (displayChange)
    return m.changePct == null
      ? '--'
      : `${m.changePct >= 0 ? '+' : ''}${m.changePct.toFixed(1)}%`;
  if (typeof m.value === 'string') return m.value.slice(0, 12);
  if (typeof m.value !== 'number') return '--';
  if (
    m.unit === 'microUSD' ||
    m.id.startsWith('sifto.cost.') ||
    m.id === 'cf.cost'
  )
    return `$${(m.value / 1_000_000).toFixed(2)}`.slice(0, 12);
  if (m.id.endsWith('.co2')) return `${Math.round(m.value)}ppm`;
  if (m.id === 'weather.aqi') return String(Math.round(m.value));
  if (
    m.value === 0 &&
    (m.id.startsWith('fx.') ||
      m.id.startsWith('index.') ||
      m.id.startsWith('commodity.') ||
      m.id.startsWith('crypto.') ||
      m.id === 'sentiment.vix')
  )
    return '0';
  if (
    m.id.startsWith('fx.') ||
    m.id.startsWith('commodity.') ||
    m.id === 'sentiment.vix'
  )
    return m.value.toFixed(2);
  if (m.id.startsWith('index.')) return m.value.toFixed(1);
  if (m.id.startsWith('crypto.')) return String(Math.round(m.value));
  if (m.id.startsWith('yield.') && m.unit === '%')
    return `${m.value.toFixed(2)}%`;
  if (m.unit === '%' || m.id.startsWith('sifto.budget.'))
    return `${m.value.toFixed(1)}%`;
  if (Math.abs(m.value) >= 1e9) return `${(m.value / 1e9).toFixed(1)}B`;
  if (Math.abs(m.value) >= 1e6) return `${(m.value / 1e6).toFixed(1)}M`;
  if (Math.abs(m.value) >= 1e3 && !m.id.startsWith('fx.'))
    return `${(m.value / 1e3).toFixed(1)}K`;
  return `${m.value}${m.id.startsWith('fx.') ? '' : m.unit}`.slice(0, 12);
}
