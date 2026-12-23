import { boundedArray,boundedCount,boundedText,isIsoDate,isUtcInstant,normalizeSourceMeta,objectValue,safeSourceUrl,type DailyRailCoverage,type DailyRailEvent,type DailyRailRoute,type DailyRailStaticRegistry,type DailyStatus,type DailyTransitPayload } from './daily-life-contract.ts';

const STATUS:ReadonlySet<DailyStatus>=new Set(['fresh','stale','unavailable','disabled','out_of_coverage','out_of_season','unknown','normal_reported','disruption_reported','no_report']);
function dailyStatus(value:unknown):DailyStatus{return typeof value==='string'&&STATUS.has(value as DailyStatus)?value as DailyStatus:'unknown';}
function timestamp(value:unknown):string|null{return value===null||value===undefined?null:isUtcInstant(value)?value:null;}
function event(value:unknown,now:Date):DailyRailEvent|null{
  const row=objectValue(value);if(!row)return null;
  const canonicalRouteId=boundedText(row.canonicalRouteId,64),routeName=boundedText(row.routeName,96),operatorName=boundedText(row.operatorName,64),
    sourceId=boundedText(row.sourceId,64),sourceEventId=boundedText(row.sourceEventId,64),summary=boundedText(row.summary,160),providerState=boundedText(row.providerState,48),
    section=row.section===null?null:boundedText(row.section,96),direction=row.direction===null?null:boundedText(row.direction,48),
    attribution=boundedText(row.attribution,160),originalSourceUrl=row.originalSourceUrl===null?null:safeSourceUrl(row.originalSourceUrl);
  if(!canonicalRouteId||!routeName||!operatorName||!sourceId||!sourceEventId||!summary||!providerState||!attribution||
      (row.section!==null&&row.section!==undefined&&!section)||(row.direction!==null&&row.direction!==undefined&&!direction)||
      (row.originalSourceUrl!==null&&row.originalSourceUrl!==undefined&&!originalSourceUrl)||
      !['delay','suspended','cancelled','partial_service','resumed','other'].includes(String(row.kind))||!isUtcInstant(row.lastFetchedAt)||Date.parse(row.lastFetchedAt)>now.getTime())return null;
  const issuedAt=timestamp(row.issuedAt),updatedAt=timestamp(row.updatedAt),validUntil=timestamp(row.validUntil);
  if(row.issuedAt!==null&&row.issuedAt!==undefined&&!issuedAt||row.updatedAt!==null&&row.updatedAt!==undefined&&!updatedAt||row.validUntil!==null&&row.validUntil!==undefined&&!validUntil)return null;
  const revision=boundedText(row.revision,96);if(!revision)return null;
  return {canonicalRouteId,routeName,operatorName,sourceId,sourceEventId,summary,providerState,kind:row.kind as DailyRailEvent['kind'],
    section,direction,issuedAt,updatedAt,validUntil,lastFetchedAt:row.lastFetchedAt,revision,status:dailyStatus(row.status),attribution,originalSourceUrl};
}
function coverage(value:unknown):DailyRailCoverage|null{
  const row=objectValue(value);if(!row)return null;
  const prefectureCode=typeof row.prefectureCode==='string'&&/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(row.prefectureCode)?row.prefectureCode:null,
    prefectureLabel=boundedText(row.prefectureLabel,32),sourceId=boundedText(row.sourceId,64),revision=boundedText(row.revision,96);
  if(!prefectureCode||!prefectureLabel||!sourceId||!revision)return null;
  const routeCount=row.routeCount===null?null:boundedCount(row.routeCount,100_000),liveSupported=row.liveSupported===null?null:boundedCount(row.liveSupported,100_000),liveFresh=row.liveFresh===null?null:boundedCount(row.liveFresh,100_000);
  if(row.routeCount!==null&&routeCount===null||row.liveSupported!==null&&liveSupported===null||row.liveFresh!==null&&liveFresh===null)return null;
  if(routeCount!==null&&liveSupported!==null&&liveSupported>routeCount||liveSupported!==null&&liveFresh!==null&&liveFresh>liveSupported)return null;
  return {prefectureCode,prefectureLabel,routeCount,liveSupported,liveFresh,status:dailyStatus(row.status),sourceId,revision};
}
function sourceMeta(value:unknown,now:Date){return normalizeSourceMeta(value,now);}
function staticRegistry(value:unknown,now:Date):DailyRailStaticRegistry|null{
  const row=objectValue(value);if(!row)return null;
  const registryId=boundedText(row.registryId,64),generatedAt=row.generatedAt,baseDate=row.baseDate,boundaryBaseDate=row.boundaryBaseDate,
    crs=boundedText(row.crs,48),license=boundedText(row.license,32),attribution=boundedText(row.attribution,160);
  const version=boundedCount(row.version,100),routeCount=boundedCount(row.routeCount,100_000),crossPrefectureRouteCount=boundedCount(row.crossPrefectureRouteCount,100_000);
  if(!registryId||!isUtcInstant(generatedAt)||Date.parse(generatedAt)>now.getTime()||!isIsoDate(baseDate)||!isIsoDate(boundaryBaseDate)||!crs||!license||!attribution||
    version===null||version<1||routeCount===null||crossPrefectureRouteCount===null||crossPrefectureRouteCount>routeCount)return null;
  const sourceUrls=boundedArray(row.sourceUrls,8,item=>safeSourceUrl(item)).filter((item):item is string=>item!==null);
  if(sourceUrls.length<1)return null;
  return {registryId,version,generatedAt,baseDate,boundaryBaseDate,crs,routeCount,crossPrefectureRouteCount,license,attribution,sourceUrls};
}
function route(value:unknown,now:Date):DailyRailRoute|null{
  const row=objectValue(value);if(!row)return null;
  const canonicalRouteId=boundedText(row.canonicalRouteId,64),routeName=boundedText(row.routeName,96),operatorName=boundedText(row.operatorName,64),categoryCode=boundedText(row.categoryCode,16),meta=sourceMeta(row.meta,now);
  if(!canonicalRouteId||!routeName||!operatorName||!categoryCode||!meta)return null;
  const reported=row.event===null?null:event(row.event,now);if(row.event!==null&&!reported)return null;
  return {canonicalRouteId,routeName,operatorName,categoryCode,status:dailyStatus(row.status),event:reported,meta};
}

/** Normalizes only authorized rail status inputs. It has no bus feed or vehicle-position path. */
export function normalizeDailyTransit(value:unknown,now:Date):DailyTransitPayload|null{
  const row=objectValue(value),meta=sourceMeta(row?.meta,now),national=objectValue(row?.nationwide),region=objectValue(row?.region),staticData=staticRegistry(row?.staticRegistry,now);
  if(!row||!meta||!national||!region||!staticData)return null;
  const nationalMeta=sourceMeta(national.meta,now),regionMeta=sourceMeta(region.meta,now),favoritesMeta=sourceMeta(row.favoritesMeta,now);
  if(!nationalMeta||!regionMeta||!favoritesMeta)return null;
  const nationwideEvents=boundedArray(national.events,8,item=>event(item,now));
  const regionRoutes=boundedArray(region.routes,10,item=>route(item,now));
  const favoriteRoutes=boundedArray(row.favoriteRoutes,8,item=>route(item,now));
  const favoriteEvents=boundedArray(row.favoriteEvents,8,item=>event(item,now));
  const coverageRows=boundedArray(national.coverage,47,coverage);
  const seen=new Set(coverageRows.map(item=>item.prefectureCode));
  if(coverageRows.length!==47||seen.size!==47)return null;
  const code=region.code===null?null:typeof region.code==='string'&&/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(region.code)?region.code:null,
    label=region.label===null?null:boundedText(region.label,32),totalRoutes=region.totalRoutes===null?null:boundedCount(region.totalRoutes,100_000),
    page=boundedCount(region.page,100_000),pageCount=boundedCount(region.pageCount,10_000);
  if(region.code!==null&&!code||region.label!==null&&!label)return null;
  if(region.totalRoutes!==null&&totalRoutes===null||page===null||page<0||pageCount===null||pageCount<0||pageCount>0&&page>=pageCount)return null;
  const result:DailyTransitPayload={version:1,status:dailyStatus(row.status),attribution:meta.attribution,revision:meta.revision,
    staticRegistry:staticData,nationwide:{events:nationwideEvents,coverage:coverageRows.sort((a,b)=>a.prefectureCode.localeCompare(b.prefectureCode)),meta:nationalMeta},
    region:{code,label,routes:regionRoutes,totalRoutes,page,pageCount,meta:regionMeta},favoriteRoutes,favoriteEvents,favoritesMeta,meta};
  if(new TextEncoder().encode(JSON.stringify(result)).byteLength>28_000)return null;
  return result;
}
