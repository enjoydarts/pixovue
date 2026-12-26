import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from '../types.ts';
import { resolveCoarseLocality } from './locality.ts';
import type { AstronomyEnv } from './astronomy.ts';
import { readAuthorizedLocation, type AuthorizedLocation } from './location.ts';

export const WEATHER_CACHE_SECONDS = 30 * 60;

export type WeatherPayload = {
  version: 1;
  status: 'ok' | 'partial';
  location: { label: string | null; observed_at: string };
  current: { temperature_c: number; weather_code: number; humidity_pct: number } | null;
  hourly: Array<{ time: string; temperature_c: number; precipitation_pct: number; weather_code: number }>;
  daily: Array<{ date: string; min_c: number; max_c: number; weather_code: number; precipitation_pct: number }>;
  jma: null;
  metrics: {
    current: { wind_mps_x10: number | null; wind_direction_deg: number | null; gust_mps_x10: number | null;
      feels_like_c: number | null; pressure_hpa: number | null; precipitation_mm_x10: number | null } | null;
    hourly: Array<{ time: string; humidity_pct: number | null; wind_mps_x10: number | null }>;
    daily: Array<{ date: string; max_wind_mps_x10: number | null }>;
  };
  outdoor?: {currentUvIndex:number|null;hourly:Array<{time:string;temperatureC:number|null;apparentTemperatureC:number|null;humidityPct:number|null;windKmh:number|null;windGustKmh:number|null;precipitationPct:number|null;uvIndex:number|null}>;
    dailyUvMax:Array<{date:string;uvIndexMax:number|null}>};
  home?: WeatherArchive;
  scope?: string;
};

type HourV2 = { time: string; temperature_c: number | null; precipitation_pct: number | null; weather_code: number | null; is_day: boolean | null };
type DayV2 = { date: string; min_c: number | null; max_c: number | null; weather_code: number | null; precipitation_pct: number | null };
export type WeatherPayloadV2 = Omit<WeatherPayload, 'version' | 'current' | 'hourly' | 'daily' | 'outdoor' | 'home' | 'scope'> & {
  version: 2;
  location: WeatherPayload['location'] & { site_id?: string };
  current: { temperature_c: number | null; weather_code: number | null; humidity_pct: number | null } | null;
  hourly: HourV2[];
  daily: DayV2[];
};
type WeatherArchive = Pick<WeatherPayloadV2, 'current' | 'hourly' | 'daily' | 'metrics'> & {
  outdoorHourly: NonNullable<WeatherPayload['outdoor']>['hourly'];
};

type RecordValue = Record<string, unknown>;
const HOUR = 3600000;
const WMO_CODES = new Set([0, 1, 2, 3, 45, 48, 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 99]);
const currentUnits = { temperature_2m: '°C', relative_humidity_2m: '%', apparent_temperature: '°C',
  precipitation: 'mm', weather_code: 'wmo code', pressure_msl: 'hPa', wind_speed_10m: 'm/s',
  wind_direction_10m: '°', wind_gusts_10m: 'm/s',uv_index:'index' };
const hourlyUnits = { temperature_2m: '°C', relative_humidity_2m: '%', precipitation_probability: '%',
  weather_code: 'wmo code', wind_speed_10m: 'm/s',apparent_temperature:'°C',wind_gusts_10m:'m/s',uv_index:'index' };
const dailyUnits = { temperature_2m_min: '°C', temperature_2m_max: '°C', weather_code: 'wmo code',
  precipitation_probability_max: '%', wind_speed_10m_max: 'm/s',uv_index_max:'index' };

function record(value: unknown): RecordValue | null {
  return value && typeof value === 'object' && !Array.isArray(value) ? value as RecordValue : null;
}
function finite(value: unknown, min: number, max: number): value is number {
  return typeof value === 'number' && Number.isFinite(value) && value >= min && value <= max;
}
function rounded(value: unknown, min: number, max: number, scale = 1): number | null {
  return finite(value, min, max) ? Math.round(value * scale) : null;
}
function weatherCode(value: unknown): number | null {
  return typeof value === 'number' && WMO_CODES.has(value) ? value : null;
}
function jstTime(epoch: number): string { return new Date(epoch + 9 * HOUR).toISOString().slice(0, 16); }
function jstEpoch(value: unknown): number | null {
  if (typeof value !== 'string' || !/^\d{4}-\d\d-\d\dT\d\d:\d\d$/.test(value)) return null;
  const epoch = Date.parse(`${value}+09:00`);
  return Number.isFinite(epoch) && jstTime(epoch) === value ? epoch : null;
}
function correctUnits(value: unknown, units: Record<string, string>): boolean {
  const actual = record(value);
  return !!actual && actual.time === 'iso8601' && Object.entries(units).every(([name, unit]) =>
    actual[name] === unit || (unit === 'index' && actual[name] === ''));
}
function indexedRows(section: RecordValue, fields: string[], limit: number): RecordValue[] | null {
  const times = section.time;
  if (!Array.isArray(times) || times.length > limit) return null;
  const arrays: unknown[][] = [];
  for (const field of fields) {
    const entries = section[field];
    if (!Array.isArray(entries) || entries.length !== times.length) return null;
    arrays.push(entries);
  }
  return times.map((time, i) => Object.fromEntries([['time', time], ...fields.map((field, j) => [field, arrays[j]![i]])]));
}

export async function fetchWeather(env: AstronomyEnv, now: Date, fetcher: typeof fetch = fetch, verifiedLocation?: AuthorizedLocation): Promise<Envelope<WeatherPayload> | null> {
  try {
    const nowMs = now.getTime();
    const location = verifiedLocation ?? await readAuthorizedLocation(env, now, fetcher, 24 * HOUR);
    if (!location) return null;
    const {latitude:lat, longitude:lon} = location;
    const locationTime = Date.parse(location.observedAt);

    const url = new URL('https://api.open-meteo.com/v1/forecast');
    url.searchParams.set('latitude', lat.toFixed(2));
    url.searchParams.set('longitude', lon.toFixed(2));
    url.searchParams.set('timezone', 'Asia/Tokyo');
    url.searchParams.set('forecast_days', '7');
    url.searchParams.set('temperature_unit', 'celsius');
    url.searchParams.set('wind_speed_unit', 'ms');
    url.searchParams.set('precipitation_unit', 'mm');
    url.searchParams.set('current', Object.keys(currentUnits).join(','));
    url.searchParams.set('hourly', [...Object.keys(hourlyUnits), 'is_day'].join(','));
    url.searchParams.set('daily', Object.keys(dailyUnits).join(','));
    const root = record(await requestJson(url.href, { headers: { Accept: 'application/json' } }, fetcher, 65536, 8000));
    const c = record(root?.current), h = record(root?.hourly), d = record(root?.daily);
    if (!root || !c || !h || !d || root.utc_offset_seconds !== 32400 ||
        !correctUnits(root.current_units, currentUnits) || !correctUnits(root.hourly_units, hourlyUnits) ||
        !correctUnits(root.daily_units, dailyUnits)) return null;

    const ct = jstEpoch(c.time);
    if (ct === null || ct > nowMs || nowMs - ct > HOUR) return null;
    const temp = rounded(c.temperature_2m, -100, 100), humidity = rounded(c.relative_humidity_2m, 0, 100), code = weatherCode(c.weather_code);
    const current = temp === null || humidity === null || code === null ? null :
      { temperature_c: temp, weather_code: code, humidity_pct: humidity };
    const modeledMetrics = {
      wind_mps_x10: rounded(c.wind_speed_10m, 0, 200, 10), wind_direction_deg: rounded(c.wind_direction_10m, 0, 360),
      gust_mps_x10: rounded(c.wind_gusts_10m, 0, 300, 10), feels_like_c: rounded(c.apparent_temperature, -100, 100),
      pressure_hpa: rounded(c.pressure_msl, 0, 2000), precipitation_mm_x10: rounded(c.precipitation, 0, 1000, 10),
    };
    const currentMetrics = current ? modeledMetrics : null;
    const hasDaylight = h.is_day != null;
    const daylightUnit = record(root.hourly_units)?.is_day;
    if (hasDaylight && daylightUnit !== '' && daylightUnit !== 'dimensionless') return null;
    const rawHours = indexedRows(h, hasDaylight ? [...Object.keys(hourlyUnits), 'is_day'] : Object.keys(hourlyUnits), 168);
    const rawDays = indexedRows(d, Object.keys(dailyUnits), 7);
    if (!rawHours || !rawDays) return null;
    const hourly: WeatherPayload['hourly'] = [], hourlyMetrics: WeatherPayload['metrics']['hourly'] = [];
    const outdoorHourly:NonNullable<WeatherPayload['outdoor']>['hourly']=[];
    const currentUv=rounded(c.uv_index,0,50,10);
    const daily: WeatherPayload['daily'] = [], dailyMetrics: WeatherPayload['metrics']['daily'] = [];
    const home: WeatherArchive = {
      current: temp === null && humidity === null && code === null ? null : { temperature_c: temp, humidity_pct: humidity, weather_code: code },
      hourly: [], daily: [], metrics: { current: modeledMetrics, hourly: [], daily: [] }, outdoorHourly: [],
    };
    const start = Math.floor(nowMs / HOUR) * HOUR;
    let previous = -Infinity;
    for (const row of rawHours) {
      const epoch = jstEpoch(row.time);
      if (epoch === null || epoch <= previous || epoch % HOUR !== 0) return null;
      previous = epoch;
      // Three extra hours let the stale-grace cache continue to serve a rolling 24-hour window.
      if(epoch>=start&&epoch<start+27*HOUR){
        const time=isoSeconds(new Date(epoch)),temp=rounded(row.temperature_2m,-100,70),apparent=rounded(row.apparent_temperature,-120,80),
          humidity=rounded(row.relative_humidity_2m,0,100),wind=rounded(row.wind_speed_10m,0,500/3.6,10),gust=rounded(row.wind_gusts_10m,0,600/3.6,10),
          rain=rounded(row.precipitation_probability,0,100),rawUv=rounded(row.uv_index,0,50,10),uv=rawUv===null?null:rawUv/10;
        const point = {time,temperatureC:temp,apparentTemperatureC:apparent,humidityPct:humidity,windKmh:wind===null?null:wind*0.36,
          windGustKmh:gust===null?null:gust*0.36,precipitationPct:rain,uvIndex:uv};
        if (epoch < start + 24 * HOUR) outdoorHourly.push(point);
        home.outdoorHourly.push(point);
      }
      if (epoch < start || epoch >= start + 16 * HOUR) continue;
      const temperature = rounded(row.temperature_2m, -100, 100), rain = rounded(row.precipitation_probability, 0, 100), wmo = weatherCode(row.weather_code);
      const time = jstTime(epoch);
      const rh = rounded(row.relative_humidity_2m, 0, 100), wind = rounded(row.wind_speed_10m, 0, 200, 10);
      home.hourly.push({ time, temperature_c: temperature, precipitation_pct: rain, weather_code: wmo,
        is_day: row.is_day === 0 ? false : row.is_day === 1 ? true : null });
      home.metrics.hourly.push({ time, humidity_pct: rh, wind_mps_x10: wind });
      if (epoch >= start + 8 * HOUR || temperature === null || rain === null || wmo === null) continue;
      hourly.push({ time, temperature_c: temperature, precipitation_pct: rain, weather_code: wmo });
      if (rh !== null || wind !== null) hourlyMetrics.push({ time, humidity_pct: rh, wind_mps_x10: wind });
    }
    const today = jstTime(nowMs).slice(0, 10);
    const todayStart = jstEpoch(`${today}T00:00`)!;
    previous = -Infinity;
    const dailyUvMax:NonNullable<WeatherPayload['outdoor']>['dailyUvMax']=[];
    for (const row of rawDays) {
      if (typeof row.time !== 'string') return null;
      const epoch = jstEpoch(`${row.time}T00:00`);
      if (epoch === null || epoch <= previous) return null;
      previous = epoch;
      if (epoch < todayStart || epoch >= todayStart + 7 * 24 * HOUR) continue;
      const maxWind = rounded(row.wind_speed_10m_max, 0, 200, 10);
      const min = rounded(row.temperature_2m_min, -100, 100), max = rounded(row.temperature_2m_max, -100, 100);
      const rain = rounded(row.precipitation_probability_max, 0, 100), wmo = weatherCode(row.weather_code);
      const reversed = finite(row.temperature_2m_min, -100, 100) && finite(row.temperature_2m_max, -100, 100) && row.temperature_2m_min > row.temperature_2m_max;
      home.daily.push({ date: row.time, min_c: reversed ? null : min, max_c: reversed ? null : max, weather_code: wmo, precipitation_pct: rain });
      home.metrics.daily.push({ date: row.time, max_wind_mps_x10: maxWind });
      if (epoch >= todayStart + 5 * 24 * HOUR) continue;
      const rawUv = rounded(row.uv_index_max, 0, 50, 10);
      dailyUvMax.push({ date: row.time, uvIndexMax: rawUv === null ? null : rawUv / 10 });
      if (min === null || max === null || reversed || rain === null || wmo === null) continue;
      daily.push({ date: row.time, min_c: min, max_c: max, weather_code: wmo, precipitation_pct: rain });
      dailyMetrics.push({ date: row.time, max_wind_mps_x10: maxWind });
    }
    if (!home.current && !home.hourly.length && !home.daily.length && currentUv === null && Object.values(modeledMetrics).every(value => value === null)) return null;
    const label = await resolveCoarseLocality(lat, lon, fetcher);
    const status = current && hourly.length === 8 && daily.length === 5 ? 'ok' : 'partial';
    const payload: WeatherPayload = { version: 1, status, location: { label, observed_at: isoSeconds(new Date(locationTime)) },
      current, hourly, daily, jma: null, metrics: { current: currentMetrics, hourly: hourlyMetrics, daily: dailyMetrics },
      outdoor:{currentUvIndex:currentUv===null?null:currentUv/10,hourly:outdoorHourly,dailyUvMax}, home };
    return makeEnvelope('open-meteo', isoSeconds(new Date(ct)), now, WEATHER_CACHE_SECONDS, payload, status);
  } catch (error) {
    if (error instanceof SourceError && [401, 403, 429].includes(error.status)) throw error;
    return null;
  }
}

export function projectWeatherV2(data: Envelope<WeatherPayload>, now: Date, siteId?: string): Envelope<WeatherPayloadV2> {
  const p = data.payload;
  if (!p) return { ...data, payload: null };
  const start = Math.floor(now.getTime() / HOUR) * HOUR + HOUR;
  const firstHour = jstTime(start), endHour = jstTime(start + 12 * HOUR);
  const today = jstTime(now.getTime()).slice(0, 10);
  const endDate = jstTime(now.getTime() + 7 * 24 * HOUR).slice(0, 10);
  const hourInWindow = (item: { time: string }) => item.time >= firstHour && item.time < endHour;
  const dayInWindow = (item: { date: string }) => item.date >= today && item.date < endDate;
  const hourly = (p.home?.hourly ?? p.hourly.map(item => ({ ...item, is_day: null }))).filter(hourInWindow);
  const daily = (p.home?.daily ?? p.daily).filter(dayInWindow);
  const current = p.home ? p.home.current : p.current;
  const metrics = p.home?.metrics ?? p.metrics;
  const status = current && Object.values(current).every(value => value !== null) &&
    hourly.length === 12 && hourly.every(item => item.temperature_c !== null && item.precipitation_pct !== null && item.weather_code !== null) &&
    daily.length === 7 && daily.every(item => item.min_c !== null && item.max_c !== null && item.precipitation_pct !== null && item.weather_code !== null) ? 'ok' : 'partial';
  return { ...data, status: data.status === 'stale' ? 'stale' : status, payload: {
    version: 2, status, location: siteId ? { ...p.location, site_id: siteId } : p.location, current, hourly, daily, jma: null,
    metrics: { current: metrics.current, hourly: metrics.hourly.filter(hourInWindow), daily: metrics.daily.filter(dayInWindow) },
  } };
}
