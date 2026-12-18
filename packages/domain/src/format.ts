import type { FeedPage } from '@pixovue/contracts';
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
): FeedPage[] {
  const byId = new Map(metrics.map((metric) => [metric.id, metric]));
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
          : formatValue(m);
    const change = m.changePct;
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
                ? palette.up
                : palette.down;
    return {
      id,
      label: labels[id] ?? id.slice(0, 12).toUpperCase(),
      value,
      color,
      quality,
      estimate: m.estimate,
      freshUntil: m.freshUntil,
      expiresAt: m.expiresAt,
      durationSec,
      icon:
        change === undefined || change === null
          ? 'none'
          : change >= 0
            ? 'up'
            : 'down',
    };
  });
}
function formatValue(m: Metric): string {
  if (m.changePct !== undefined)
    return m.changePct === null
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
  if (m.unit === '%' || m.id.startsWith('sifto.budget.'))
    return `${m.value.toFixed(1)}%`;
  if (Math.abs(m.value) >= 1e9) return `${(m.value / 1e9).toFixed(1)}B`;
  if (Math.abs(m.value) >= 1e6) return `${(m.value / 1e6).toFixed(1)}M`;
  if (Math.abs(m.value) >= 1e3 && !m.id.startsWith('fx.'))
    return `${(m.value / 1e3).toFixed(1)}K`;
  return `${m.value}${m.id.startsWith('fx.') ? '' : m.unit}`.slice(0, 12);
}
