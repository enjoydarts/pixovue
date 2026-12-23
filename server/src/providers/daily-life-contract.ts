import type { Envelope } from '../types.ts';

export type DailyStatus='fresh'|'stale'|'unavailable'|'disabled'|'out_of_coverage'|'out_of_season'|'unknown'|'normal_reported'|'disruption_reported'|'no_report';
export type DailyKind='observation'|'estimate'|'forecast'|'schedule'|'official_statistic'|'operator_status';
export type DailySourceMeta={sourceId:string;attribution:string;status:DailyStatus;kind:DailyKind;fetchedAt:string;observedAt?:string|null;issuedAt?:string|null;validAt?:string|null;periodStart?:string|null;periodEnd?:string|null;expiresAt?:string|null;revision:string;reasonCode?:string|null};
export type DailyProductId='regular'|'premium'|'diesel'|'kerosene';
export type DailyFuelPoint={product:DailyProductId;label:string;value:number|null;unit:string};
export type DailyFuelHistoryPoint={periodEnd:string;value:number|null};
export type DailyFuelPayload={version:1;status:DailyStatus;attribution:string;revision:string;prefecture:{code:string|null;label:string|null;meta:DailySourceMeta};national:{products:DailyFuelPoint[];meta:DailySourceMeta};products:DailyFuelPoint[];prefectureComparison:Array<{code:string;label:string;value:number|null}>;comparisonProduct:DailyProductId;history:DailyFuelHistoryPoint[];meta:DailySourceMeta};

export type DailyPricePoint={seriesId:string;itemLabel:string;geographyId:string;geographyLabel:string;value:number|null;unit:string;frequency:'daily'|'weekly'|'monthly';periodStart:string;periodEnd:string;surveyMethod:string;baseYear?:number;yearOverYearPct?:number|null;meta:DailySourceMeta};
export type DailySeriesHistoryPoint={periodEnd:string;value:number|null;yearOverYearPct?:number|null};
export type DailyCpiSeries={definition:DailyPricePoint;history:DailySeriesHistoryPoint[]};
export type DailyCpiPayload={version:1;status:DailyStatus;attribution:string;revision:string;seriesCatalog:DailyCpiSeries[];meta:DailySourceMeta};
export type DailyCostPayload={version:1;status:DailyStatus;attribution:string;revision:string;cards:DailyPricePoint[];selectedSeries:{definition:DailyPricePoint;history:DailySeriesHistoryPoint[]}|null;cpi:{series:DailyPricePoint[];selectedSeriesId:string|null;history:DailySeriesHistoryPoint[]};meta:DailySourceMeta;seriesCatalog?:Array<{definition:DailyPricePoint;history:DailySeriesHistoryPoint[]}>};

export type DailyOutdoorPoint={time:string;temperatureC:number|null;apparentTemperatureC:number|null;humidityPct:number|null;windKmh:number|null;windGustKmh:number|null;precipitationPct:number|null;uvIndex:number|null};
export type DailyOutdoorPayload={version:1;status:DailyStatus;attribution:string;revision:string;weather:{status:DailyStatus;current:DailyOutdoorPoint|null;hourly:DailyOutdoorPoint[];dailyUvMax:Array<{date:string;uvIndexMax:number|null}>;meta:DailySourceMeta};wbgt:{observed:{value:number|null;location:string|null;distanceKm:number|null;meta:DailySourceMeta};forecast:Array<{time:string;value:number|null;meta:DailySourceMeta}>;meta:DailySourceMeta};alert:{status:DailyStatus;level:string|null;area:string|null;issuedAt:string|null;validUntil:string|null;sourceUrl:string|null;meta:DailySourceMeta};meta:DailySourceMeta};

export type DailyRailEvent={canonicalRouteId:string;routeName:string;operatorName:string;sourceId:string;sourceEventId:string;summary:string;providerState:string;kind:'delay'|'suspended'|'cancelled'|'partial_service'|'resumed'|'other';section:string|null;direction:string|null;issuedAt:string|null;updatedAt:string|null;validUntil:string|null;lastFetchedAt:string;revision:string;status:DailyStatus;attribution:string;originalSourceUrl:string|null};
export type DailyRailRoute={canonicalRouteId:string;routeName:string;operatorName:string;categoryCode:string;status:DailyStatus;event:DailyRailEvent|null;meta:DailySourceMeta};
export type DailyRailCoverage={prefectureCode:string;prefectureLabel:string;routeCount:number|null;liveSupported:number|null;liveFresh:number|null;status:DailyStatus;sourceId:string;revision:string};
export type DailyRailStaticRegistry={registryId:string;version:number;generatedAt:string;baseDate:string;boundaryBaseDate:string;crs:string;routeCount:number;crossPrefectureRouteCount:number;license:string;attribution:string;sourceUrls:string[]};
export type DailyTransitPayload={version:1;status:DailyStatus;attribution:string;revision:string;staticRegistry:DailyRailStaticRegistry;nationwide:{events:DailyRailEvent[];coverage:DailyRailCoverage[];meta:DailySourceMeta};region:{code:string|null;label:string|null;routes:DailyRailRoute[];totalRoutes:number|null;page:number;pageCount:number;meta:DailySourceMeta};favoriteRoutes:DailyRailRoute[];favoriteEvents:DailyRailEvent[];favoritesMeta:DailySourceMeta;meta:DailySourceMeta};

export type DailyLifeScene='transit'|'fuel_prices'|'cost_of_living'|'outdoor_conditions';
export type DailyLifePayload=DailyTransitPayload|DailyFuelPayload|DailyCostPayload|DailyOutdoorPayload;
export type DailyLifeEnvelope=Envelope<DailyLifePayload>;

export function boundedText(value:unknown,maxBytes:number):string|null{
  if(typeof value!=='string'||!Number.isSafeInteger(maxBytes)||maxBytes<1)return null;
  let result='',size=0;
  for(const char of value.trim()){
    const bytes=new TextEncoder().encode(char).byteLength;
    if(size+bytes>maxBytes)break;
    result+=char;size+=bytes;
  }
  return result||null;
}
export function safeSourceUrl(value:unknown,maxBytes=192):string|null{
  if(typeof value!=='string'||value.length>2048)return null;
  try{const url=new URL(value);return url.protocol==='https:'&&!url.username&&!url.password&&new TextEncoder().encode(url.href).byteLength<=maxBytes?url.href:null;}catch{return null;}
}
export function finiteValue(value:unknown,min=-1e12,max=1e12):number|null{
  return typeof value==='number'&&Number.isFinite(value)&&value>=min&&value<=max?value:null;
}
export function isUtcInstant(value:unknown):value is string{
  return typeof value==='string'&&/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$/.test(value)&&Number.isFinite(Date.parse(value))&&new Date(value).toISOString().replace('.000Z','Z')===value;
}
export function isIsoDate(value:unknown):value is string{
  return typeof value==='string'&&/^\d{4}-\d{2}-\d{2}$/.test(value)&&Number.isFinite(Date.parse(`${value}T00:00:00Z`))&&new Date(`${value}T00:00:00Z`).toISOString().slice(0,10)===value;
}
export function objectValue(value:unknown):Record<string,unknown>|null{
  return value&&typeof value==='object'&&!Array.isArray(value)?value as Record<string,unknown>:null;
}
export function normalizeSourceMeta(value:unknown,now:Date):DailySourceMeta|null{
  const row=objectValue(value);if(!row)return null;
  const sourceId=boundedText(row.sourceId,64),attribution=boundedText(row.attribution,160),revision=boundedText(row.revision,96);
  const status=row.status,kind=row.kind,fetchedAt=row.fetchedAt;
  if(!sourceId||!attribution||!revision||!isUtcInstant(fetchedAt)||Date.parse(fetchedAt)>now.getTime()||
      !['fresh','stale','unavailable','disabled','out_of_coverage','out_of_season','unknown','normal_reported','disruption_reported','no_report'].includes(String(status))||
      !['observation','estimate','forecast','schedule','official_statistic','operator_status'].includes(String(kind)))return null;
  const output:DailySourceMeta={sourceId,attribution,status:status as DailyStatus,kind:kind as DailyKind,fetchedAt,revision};
  for(const key of ['observedAt','issuedAt','validAt','periodStart','periodEnd','expiresAt'] as const){
    const candidate=row[key];if(candidate===undefined||candidate===null)continue;
    const valid=key==='periodStart'||key==='periodEnd'?isIsoDate(candidate):isUtcInstant(candidate);
    if(!valid)return null;
    (output as unknown as Record<string,unknown>)[key]=candidate;
  }
  if(row.reasonCode!==undefined&&row.reasonCode!==null){const reason=boundedText(row.reasonCode,48);if(!reason)return null;output.reasonCode=reason;}
  return output;
}
export function boundedCount(value:unknown,max:number):number|null{
  return typeof value==='number'&&Number.isSafeInteger(value)&&value>=0&&value<=max?value:null;
}
export function sourceUrlOrNull(value:unknown,maxBytes=192):string|null{
  if(value===null||value===undefined||value==='')return null;
  return safeSourceUrl(value,maxBytes);
}
export function boundedArray<T>(value:unknown,max:number,normalize:(item:unknown)=>T|null):T[]{
  if(!Array.isArray(value))return[];
  const output:T[]=[];
  const inspected=Math.min(value.length,Math.max(max*4,16));
  for(let index=0;index<inspected;index++){const normalized=normalize(value[index]);if(normalized!==null)output.push(normalized);if(output.length>=max)break;}
  return output;
}
