import type { KVNamespace } from '@cloudflare/workers-types';
import type { Metric } from '@pixovue/domain';
import { fetchBitbank } from './bitbank.js';
import { fetchCloudflareD1 } from './cloudflare.js';
import { fetchCloudflareBilling } from './cloudflare-billing.js';
import { fetchCoinGecko } from './coingecko.js';
import { fetchEodhdMetals, fetchEodhdOil, fetchEodhdQuotes } from './eodhd.js';
import { resolveJmaAreaCode } from './jma-areas.js';
import { fetchJmaWarning } from './jma-warning.js';
import { fetchJquantsTopix } from './jquants.js';
import { fetchMacroCalendar } from './macro.js';
import { marketSessionMetrics } from './market-calendar.js';
import { fetchOpenMeteo, type OpenMeteoLocation } from './open-meteo.js';
import { fetchSiftoSummary } from './sifto-live.js';
import { fetchTreasuryYields } from './treasury.js';
import type { ProviderEnv } from './policy.js';

export async function collectProductionMetrics(
  id: string,
  env: ProviderEnv & { SNAPSHOTS: KVNamespace },
  now: Date,
  location: OpenMeteoLocation | null,
  locationKey: string | null,
  locationQuality?: string,
  locationObservedAt?: string | null,
): Promise<Metric[]> {
  switch (id) {
    case 'open-meteo-weather':
    case 'open-meteo-aqi':
      if (!location || !locationKey) return [];
      return (await fetchOpenMeteo(id, location, now)).map((metric) => ({
        ...metric,
        extra: { ...metric.extra, locationKey },
      }));
    case 'jma-warning': {
      if (!location || !locationKey) return [];
      const area = await resolveJmaAreaCode(
        env.SNAPSHOTS,
        location.lat,
        location.lon,
      );
      const metrics = await fetchJmaWarning(area ?? '', now);
      const locationFreshUntil =
        locationQuality === 'manual'
          ? Infinity
          : Date.parse(locationObservedAt ?? '') + 3600000;
      return metrics.map((metric) => ({
        ...metric,
        quality:
          metric.quality === 'ok' && !(locationFreshUntil > now.getTime())
            ? 'stale'
            : metric.quality,
        freshUntil:
          locationFreshUntil > now.getTime()
            ? new Date(
                Math.min(Date.parse(metric.freshUntil), locationFreshUntil),
              ).toISOString()
            : now.toISOString(),
        extra: { ...metric.extra, locationKey },
      }));
    }
    case 'coingecko':
      return env.COINGECKO_API_KEY
        ? fetchCoinGecko(now, env.COINGECKO_API_KEY)
        : fetchBitbank(now);
    case 'treasury':
      return fetchTreasuryYields(now);
    case 'market-calendar':
      return marketSessionMetrics(now);
    case 'macro-calendar':
      return fetchMacroCalendar(now);
    case 'jquants-topix':
      return fetchJquantsTopix(env.JQUANTS_API_KEY ?? '', now);
    case 'eodhd-quotes':
      return fetchEodhdQuotes(
        env.EODHD_API_TOKEN ?? '',
        now,
        fetch,
        env.SNAPSHOTS,
      );
    case 'eodhd-metals':
      return fetchEodhdMetals(env.EODHD_API_TOKEN ?? '', now);
    case 'eodhd-oil':
      return fetchEodhdOil(env.EODHD_API_TOKEN ?? '', now);
    case 'cloudflare-d1':
      return fetchCloudflareD1(
        env.CLOUDFLARE_READ_TOKEN ?? '',
        env.CLOUDFLARE_ACCOUNT_ID ?? '',
        now,
      );
    case 'cloudflare-billing':
      return fetchCloudflareBilling(
        env.CLOUDFLARE_BILLING_READ_TOKEN ?? '',
        env.CLOUDFLARE_ACCOUNT_ID ?? '',
        now,
      );
    case 'sifto':
      return fetchSiftoSummary(env.SIFTO_READ_TOKEN ?? '', now);
    default:
      throw new Error('Unknown metric provider');
  }
}
