import type { Config } from '@pixovue/contracts';
import type { D1Database } from '@cloudflare/workers-types';
import { resolveWeatherLocation as resolveVistinkWeatherLocation } from './vistink.js';

export const openMeteoLimits = {
  'open-meteo-weather': { intervalSec: 900, dailyQuota: 96 },
  'open-meteo-aqi': { intervalSec: 1800, dailyQuota: 48 },
} as const;

export type OpenMeteoProvider = keyof typeof openMeteoLimits;

export const vistinkLimits = {
  'vistink-location': { intervalSec: 900, dailyQuota: 96 },
} as const;

export const additionalProviderLimits = {
  coingecko: { intervalSec: 300, dailyQuota: 288, units: 1 },
  treasury: { intervalSec: 3600, dailyQuota: 24, units: 2 },
  'eodhd-quotes': { intervalSec: 300, dailyQuota: 288, units: 13 },
  'eodhd-metals': { intervalSec: 3600, dailyQuota: 24, units: 2 },
  'eodhd-oil': { intervalSec: 21600, dailyQuota: 4, units: 5 },
  'cloudflare-d1': { intervalSec: 1800, dailyQuota: 48, units: 1 },
  'cloudflare-billing': { intervalSec: 1800, dailyQuota: 48, units: 2 },
  sifto: { intervalSec: 300, dailyQuota: 288, units: 1 },
  'market-calendar': { intervalSec: 300, dailyQuota: 288, units: 0 },
  'jquants-topix': { intervalSec: 3600, dailyQuota: 24, units: 2 },
  'macro-calendar': { intervalSec: 3600, dailyQuota: 24, units: 8 },
  'jma-warning': { intervalSec: 300, dailyQuota: 288, units: 2 },
} as const;

export const productionProviderIds = [
  ...Object.keys(openMeteoLimits),
  ...Object.keys(vistinkLimits),
  ...Object.keys(additionalProviderLimits),
];

export interface ProviderEnv {
  FIXTURE_MODE?: string;
  OPEN_METEO_ENABLED?: string;
  VISTINK_LOCATION_READ_TOKEN?: string;
  VISTINK_LOCATION_URL?: string;
  EODHD_API_TOKEN?: string;
  COINGECKO_API_KEY?: string;
  CLOUDFLARE_READ_TOKEN?: string;
  CLOUDFLARE_BILLING_READ_TOKEN?: string;
  CLOUDFLARE_ACCOUNT_ID?: string;
  JQUANTS_API_KEY?: string;
  SIFTO_READ_TOKEN?: string;
  JMA_WARNING_ENABLED?: string;
}

export function providerLimits(id: string) {
  if (isOpenMeteo(id)) return { ...openMeteoLimits[id], units: 1 };
  if (id === 'vistink-location') return { ...vistinkLimits[id], units: 1 };
  if (Object.hasOwn(additionalProviderLimits, id))
    return additionalProviderLimits[
      id as keyof typeof additionalProviderLimits
    ];
  return { intervalSec: 60, dailyQuota: Number.MAX_SAFE_INTEGER, units: 1 };
}

export function isOpenMeteo(id: string): id is OpenMeteoProvider {
  return Object.hasOwn(openMeteoLimits, id);
}

export function isLocationProvider(id: string) {
  return isOpenMeteo(id) || id === 'jma-warning';
}

export function providerAvailable(env: ProviderEnv, id: string) {
  return env.FIXTURE_MODE === 'true'
    ? id.startsWith('fixture.')
    : (id === 'cloudflare-d1' &&
        !!env.CLOUDFLARE_READ_TOKEN &&
        /^[a-f\d]{32}$/i.test(env.CLOUDFLARE_ACCOUNT_ID ?? '')) ||
        (id === 'cloudflare-billing' &&
          !!env.CLOUDFLARE_BILLING_READ_TOKEN &&
          /^[a-f\d]{32}$/i.test(env.CLOUDFLARE_ACCOUNT_ID ?? '')) ||
        (id === 'sifto' &&
          /^pxv_[A-Za-z0-9_-]{43}$/.test(env.SIFTO_READ_TOKEN ?? '')) ||
        (id === 'jquants-topix' && !!env.JQUANTS_API_KEY) ||
        (id === 'jma-warning' && env.JMA_WARNING_ENABLED === 'true') ||
        id === 'market-calendar' ||
        id === 'macro-calendar' ||
        id === 'coingecko' ||
        id === 'treasury' ||
        ((id === 'eodhd-quotes' ||
          id === 'eodhd-metals' ||
          id === 'eodhd-oil') &&
          !!env.EODHD_API_TOKEN) ||
        (env.OPEN_METEO_ENABLED === 'true' && isOpenMeteo(id)) ||
        (id === 'vistink-location' &&
          !!env.VISTINK_LOCATION_READ_TOKEN &&
          /^[A-Za-z0-9_-]{43}$/.test(env.VISTINK_LOCATION_READ_TOKEN) &&
          (env.VISTINK_LOCATION_URL === undefined ||
            env.VISTINK_LOCATION_URL ===
              'https://api.vistink.com/v1/location'));
}

export function resolveWeatherLocation(
  db: D1Database,
  config: Config,
  env: {
    FIXTURE_MODE?: string;
    VISTINK_LOCATION_READ_TOKEN?: string;
    VISTINK_LOCATION_URL?: string;
  },
  now = new Date(),
) {
  if (env.FIXTURE_MODE === 'true')
    return resolveVistinkWeatherLocation(
      db,
      {
        ...config,
        location: { ...config.location, source: 'manual', override: true },
      },
      { ...env, VISTINK_LOCATION_READ_TOKEN: undefined },
      now,
    );
  return resolveVistinkWeatherLocation(db, config, env, now);
}

export function weatherLocation(config: Config) {
  const location = config.location.fallback;
  if (!location) return null;
  return {
    lat: Math.round(location.lat * 1000) / 1000,
    lon: Math.round(location.lon * 1000) / 1000,
    timezone: config.timezone,
  };
}

export function weatherLocationKey(config: Config) {
  const location = weatherLocation(config);
  return location ? JSON.stringify(location) : null;
}
