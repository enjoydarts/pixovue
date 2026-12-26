import { boundedArray,boundedText,finiteValue,isIsoDate,isUtcInstant,normalizeSourceMeta,objectValue,safeSourceUrl,type DailyOutdoorPayload,type DailyOutdoorPoint,type DailySourceMeta,type DailyStatus } from './daily-life-contract.ts';
import type {Envelope} from '../types.ts';
import type {WeatherPayload} from './weather.ts';

type OutdoorLocation = { label: string | null; observed_at: string | null };
export type OutdoorV2Payload = Omit<DailyOutdoorPayload, 'version'> & { version: 2; location: OutdoorLocation };

export function outdoorV2(data: Envelope<DailyOutdoorPayload>, location: OutdoorLocation): Envelope<OutdoorV2Payload> {
  return { ...data, payload: data.payload ? { ...data.payload, version: 2, location } : null };
}

function officialWbgtPeriod(now: Date): Pick<DailySourceMeta, 'status' | 'revision' | 'reasonCode' | 'periodStart' | 'periodEnd'> {
  const date = new Date(now.getTime() + 9 * 3600_000).toISOString().slice(0, 10);
  // The Ministry of the Environment published these dates for 2026 only.
  if (!date.startsWith('2026-')) return { status: 'unknown', revision: 'wbgt-period-unconfirmed', reasonCode: 'season_unconfirmed' };
  const periodStart = '2026-04-22', periodEnd = '2026-10-21';
  const period = { revision: 'wbgt-2026', periodStart, periodEnd };
  if (date < periodStart || date > periodEnd) return { ...period, status: 'out_of_season', reasonCode: 'season_closed' };
  return { ...period, status: 'unavailable', reasonCode: 'provider_not_configured' };
}

const STATUS=new Set<DailyStatus>(['fresh','stale','unavailable','disabled','out_of_coverage','out_of_season','unknown']);
function dailyStatus(value:unknown):DailyStatus{return typeof value==='string'&&STATUS.has(value as DailyStatus)?value as DailyStatus:'unknown';}
function nullableNumber(value:unknown,min:number,max:number):number|null{return value===null?null:finiteValue(value,min,max);}
function outdoorPoint(value:unknown):DailyOutdoorPoint|null{
  const row=objectValue(value);if(!row||!isUtcInstant(row.time))return null;
  const temperatureC=nullableNumber(row.temperatureC,-100,70),apparentTemperatureC=nullableNumber(row.apparentTemperatureC,-120,80),
    humidityPct=nullableNumber(row.humidityPct,0,100),windKmh=nullableNumber(row.windKmh,0,500),
    windGustKmh=nullableNumber(row.windGustKmh,0,600),precipitationPct=nullableNumber(row.precipitationPct,0,100),uvIndex=nullableNumber(row.uvIndex,0,50);
  for(const [key,val] of Object.entries({temperatureC,apparentTemperatureC,humidityPct,windKmh,windGustKmh,precipitationPct,uvIndex}))
    if(row[key]!==null&&val===null)return null;
  return {time:row.time,temperatureC,apparentTemperatureC,humidityPct,windKmh,windGustKmh,precipitationPct,uvIndex};
}
function meta(value:unknown,now:Date):DailySourceMeta|null{return normalizeSourceMeta(value,now);}

/** Returns only additional weather fields that can share the existing Open-Meteo call. */
export function dailyOutdoorOpenMeteoFields():{current:string[];hourly:string[];daily:string[]}{
  return {current:['apparent_temperature','wind_gusts_10m','uv_index'],hourly:['apparent_temperature','wind_gusts_10m','uv_index'],daily:['uv_index_max']};
}

/** Projects the existing cached weather snapshot into Outdoor without another upstream request. */
export function dailyOutdoorFromWeather(data:Envelope<WeatherPayload>,now:Date):Envelope<DailyOutdoorPayload>|null;
export function dailyOutdoorFromWeather(data:Envelope<WeatherPayload>,now:Date,version2:boolean):Envelope<DailyOutdoorPayload|OutdoorV2Payload>|null;
export function dailyOutdoorFromWeather(data:Envelope<WeatherPayload>,now:Date,version2=false):Envelope<DailyOutdoorPayload|OutdoorV2Payload>|null{
  const p=data.payload;if(!p)return null;
  const instant=(value:string)=>{const epoch=Date.parse(`${value}:00+09:00`);return Number.isFinite(epoch)?new Date(epoch).toISOString().replace('.000Z','Z'):null;};
  const currentWeather = version2 && p.home ? p.home.current : p.current;
  const currentMetrics = version2 && p.home ? p.home.metrics.current : p.metrics.current;
  const wind = (value: number | null | undefined, max: number) => value == null ? null : finiteValue(value * 0.36, 0, max);
  const current=(currentWeather||currentMetrics||version2&&p.outdoor?.currentUvIndex!=null)&&data.observedAt?{time:data.observedAt,
    temperatureC:nullableNumber(currentWeather?.temperature_c,-100,70),apparentTemperatureC:nullableNumber(currentMetrics?.feels_like_c,-120,80),humidityPct:currentWeather?.humidity_pct??null,
    windKmh:wind(currentMetrics?.wind_mps_x10,500),
    windGustKmh:wind(currentMetrics?.gust_mps_x10,600),
    precipitationPct:(()=>{const hour=Math.floor(Date.parse(data.observedAt!)/3600000)*3600000;return p.outdoor?.hourly.find(item=>Date.parse(item.time)===hour)?.precipitationPct??null;})(),
    uvIndex:p.outdoor?.currentUvIndex??null}:null;
  const savedHourly=p.outdoor?.hourly??p.hourly.map(item=>{const time=instant(item.time),metrics=p.metrics.hourly.find(value=>value.time===item.time);if(!time)return null;
    return {time,temperatureC:item.temperature_c,apparentTemperatureC:null,humidityPct:metrics?.humidity_pct??null,windKmh:metrics?.wind_mps_x10===null||metrics?.wind_mps_x10===undefined?null:metrics.wind_mps_x10/10*3.6,windGustKmh:null,precipitationPct:item.precipitation_pct,uvIndex:null};
  }).filter((item):item is NonNullable<typeof item>=>item!==null).slice(0,24);
  const start = Math.floor(now.getTime() / 3600_000) * 3600_000;
  const today = new Date(now.getTime() + 9 * 3600_000).toISOString().slice(0, 10);
  const hourly = version2 ? (p.home?.outdoorHourly ?? savedHourly).filter(point => {
    const epoch = Date.parse(point.time);
    return epoch >= start && epoch < start + 24 * 3600_000;
  }) : savedHourly;
  const dailyUvMax = (p.outdoor?.dailyUvMax ?? []).filter(point => !version2 || point.date >= today);
  const status = data.status === 'stale' ? 'stale' : (version2 ? current !== null || hourly.length > 0 : p.status === 'ok') ? 'fresh' : 'unknown';
  const weatherMeta:DailySourceMeta={sourceId:'open-meteo',attribution:'Weather data by Open-Meteo.com (CC BY 4.0). Values are model forecasts.',status,kind:'forecast',fetchedAt:data.fetchedAt,observedAt:data.observedAt,revision:`open-meteo:${data.observedAt}`};
  const outOfSeason=now.getUTCMonth()<4||now.getUTCMonth()>9||now.getUTCMonth()===9&&now.getUTCDate()>21;
  const period = version2 ? officialWbgtPeriod(now) : { status: outOfSeason ? 'out_of_season' as const : 'unavailable' as const,
    revision: 'wbgt-seasonal', reasonCode: outOfSeason ? 'season_closed' : 'provider_not_configured' };
  const wbgtMeta:DailySourceMeta={sourceId:'japan-wbgt',attribution:'環境省 熱中症予防情報サイト（WBGT）',kind:'observation',fetchedAt:data.fetchedAt,...period};
  const alertMeta:DailySourceMeta={sourceId:'jma-outdoor-alert',attribution:'公式気象警報ソース未接続',status:'unavailable',kind:'operator_status',fetchedAt:data.fetchedAt,revision:'alert-feed-unconfigured',reasonCode:'source_not_configured'};
  const payload=normalizeDailyOutdoor({status:weatherMeta.status,meta:weatherMeta,weather:{status:weatherMeta.status,current,hourly,dailyUvMax,meta:weatherMeta},
    wbgt:{meta:wbgtMeta,observed:{value:null,location:null,distanceKm:null,meta:wbgtMeta},forecast:[]},
    alert:{status:'unavailable',level:null,area:null,issuedAt:null,validUntil:null,sourceUrl:null,meta:alertMeta}},now);
  if (!payload) return null;
  const envelope = { ...data, source: 'open-meteo-outdoor', payload };
  return version2 ? outdoorV2(envelope, p.location ?? { label: null, observed_at: null }) : envelope;
}

/** Validates a combined Open-Meteo/WBGT payload; never calculates WBGT or official alerts. */
export function normalizeDailyOutdoor(value:unknown,now:Date):DailyOutdoorPayload|null{
  const row=objectValue(value),overall=meta(row?.meta,now),weather=objectValue(row?.weather),wbgt=objectValue(row?.wbgt),alert=objectValue(row?.alert);
  if(!row||!overall||!weather||!wbgt||!alert)return null;
  const weatherMeta=meta(weather.meta,now),wbgtMeta=meta(wbgt.meta,now),alertMeta=meta(alert.meta,now),observed=objectValue(wbgt.observed);
  const observedMeta=meta(observed?.meta,now);
  if(!weatherMeta||!wbgtMeta||!alertMeta||!observed||!observedMeta)return null;
  const current=weather.current===null?null:outdoorPoint(weather.current);if(weather.current!==null&&!current)return null;
  const hourly=boundedArray(weather.hourly,24,outdoorPoint);
  const sortedHourly=[...hourly].sort((a,b)=>a.time.localeCompare(b.time));
  if(sortedHourly.some((item,index)=>index>0&&item.time===sortedHourly[index-1]!.time))return null;
  const dailyUvMax=boundedArray(weather.dailyUvMax,5,item=>{const point=objectValue(item);if(!point||!isIsoDate(point.date))return null;
    const value=point.uvIndexMax===null?null:finiteValue(point.uvIndexMax,0,50);if(point.uvIndexMax!==null&&value===null)return null;return {date:point.date,uvIndexMax:value};});
  if(new Set(dailyUvMax.map(item=>item.date)).size!==dailyUvMax.length)return null;
  const wbgtValue=nullableNumber(observed.value,0,50),distance=nullableNumber(observed.distanceKm,0,100);
  if(observed.value!==null&&wbgtValue===null||observed.distanceKm!==null&&distance===null)return null;
  const observedLocation=observed.location===null?null:boundedText(observed.location,64);if(observed.location!==null&&!observedLocation)return null;
  const forecast=boundedArray(wbgt.forecast,24,item=>{
    const point=objectValue(item),itemMeta=meta(point?.meta,now);if(!point||!itemMeta||!isUtcInstant(point.time))return null;
    const number=nullableNumber(point.value,0,50);if(point.value!==null&&number===null)return null;
    return {time:point.time,value:number,meta:itemMeta};
  }).sort((a,b)=>a.time.localeCompare(b.time));
  const alertStatus=dailyStatus(alert.status),level=alert.level===null?null:boundedText(alert.level,32),area=alert.area===null?null:boundedText(alert.area,64),
    issuedAt=alert.issuedAt===null?null:alert.issuedAt,validUntil=alert.validUntil===null?null:alert.validUntil,sourceUrl=alert.sourceUrl===null?null:safeSourceUrl(alert.sourceUrl);
  if(alert.level!==null&&!level||alert.area!==null&&!area||issuedAt!==null&&!isUtcInstant(issuedAt)||validUntil!==null&&!isUtcInstant(validUntil)||alert.sourceUrl!==null&&!sourceUrl)return null;
  if(alertStatus!=='fresh'&&level!==null)return null;
  const result:DailyOutdoorPayload={version:1,status:dailyStatus(row.status),attribution:overall.attribution,revision:overall.revision,
    weather:{status:dailyStatus(weather.status),current,hourly:sortedHourly,dailyUvMax,meta:weatherMeta},
    wbgt:{observed:{value:wbgtValue,location:observedLocation,distanceKm:distance,meta:observedMeta},forecast,meta:wbgtMeta},
    alert:{status:alertStatus,level,area,issuedAt,validUntil,sourceUrl,meta:alertMeta},meta:overall};
  if(new TextEncoder().encode(JSON.stringify(result)).byteLength>28_000)return null;
  return result;
}
