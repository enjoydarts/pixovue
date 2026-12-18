import type { Config } from '@pixovue/contracts';

export const openMeteoLimits = {
  'open-meteo-weather': { intervalSec: 900, dailyQuota: 96 },
  'open-meteo-aqi': { intervalSec: 1800, dailyQuota: 48 },
} as const;

export type OpenMeteoProvider = keyof typeof openMeteoLimits;

export function isOpenMeteo(id: string): id is OpenMeteoProvider {
  return Object.hasOwn(openMeteoLimits, id);
}

export function providerAvailable(
  env: { FIXTURE_MODE?: string; OPEN_METEO_ENABLED?: string },
  id: string,
) {
  return env.FIXTURE_MODE === 'true'
    ? id.startsWith('fixture.')
    : env.OPEN_METEO_ENABLED === 'true' && isOpenMeteo(id);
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
