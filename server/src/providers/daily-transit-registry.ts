import registry from './data/railway-registry.json' with {type:'json'};
import {isoSeconds,type Envelope} from '../types.ts';
import {normalizeDailyTransit} from './daily-transit.ts';
import type {DailyTransitPayload,DailyRailEvent,DailyRailRoute,DailySourceMeta} from './daily-life-contract.ts';

const ROOT=registry as unknown as Record<string,unknown>;
const SOURCE_ID='mlit-n02-2025';
const ATTRIBUTION='国土交通省 国土数値情報 N02/N03、CC BY 4.0。Pixovueで県境との照合・路線名の正規化を実施。運行状況データではありません。';
// The firmware envelope validator accepts future expiries up to 96 hours.
// Leave margin while retaining a multi-day cache lifetime for this static registry.
const ENVELOPE_TTL_MS=72*3600_000;
const emptyEvents:DailyRailEvent[]=[];
function meta(now:Date,revision:string,status:'out_of_coverage'|'unknown'='out_of_coverage'):DailySourceMeta{
  return {sourceId:SOURCE_ID,attribution:ATTRIBUTION,status,kind:'operator_status',fetchedAt:isoSeconds(now),revision,reasonCode:'no_live_rail_feed'};
}
function code(value:string|null):boolean{return value===null||/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(value);}
function page(value:string|null):number|null{if(value===null)return 0;if(!/^\d{1,4}$/.test(value))return null;const parsed=Number(value);return parsed<=999?parsed:null;}

/** Builds the national static railway catalogue response; no upstream railway status is invented. */
export function readDailyTransitRegistry(now:Date,options:{region:string|null;page:string|null;favoriteRouteIds:string|null}):Envelope<DailyTransitPayload>|null{
  const registryData=ROOT.staticRegistry as Record<string,unknown>|undefined,rawRoutes=registryData?.routes,coverage=ROOT.coverage;
  if(!registryData||!Array.isArray(rawRoutes)||!Array.isArray(coverage)||!code(options.region))return null;
  const pageNumber=page(options.page);if(pageNumber===null)return null;
  const favoriteIds=options.favoriteRouteIds===null||options.favoriteRouteIds===''?[]:options.favoriteRouteIds.split(',');
  if(favoriteIds.length>8||favoriteIds.some(id=>id.length<8||id.length>64||!/^[a-zA-Z0-9:_-]+$/.test(id))||new Set(favoriteIds).size!==favoriteIds.length)return null;
  const routes=options.region===null?[]:rawRoutes.filter((item)=>{
    if(!item||typeof item!=='object'||Array.isArray(item))return false;
    const row=item as Record<string,unknown>;return options.region===null||Array.isArray(row.prefectureCodes)&&row.prefectureCodes.includes(options.region);
  }) as Array<Record<string,unknown>>;
  const toRoute=(item:Record<string,unknown>):DailyRailRoute=>({canonicalRouteId:String(item.canonicalRouteId),routeName:String(item.routeName),operatorName:String(item.operatorName),categoryCode:String(item.categoryCode),status:'out_of_coverage',event:null,meta:meta(now,String(registryData.registryId??SOURCE_ID))});
  const pageCount=Math.ceil(routes.length/5),effectivePage=pageCount===0?0:Math.min(pageNumber,pageCount-1);
  const start=effectivePage*5,regionRoutes=routes.slice(start,start+5).map(toRoute);
  const favoriteRoutes=rawRoutes.filter(item=>item&&typeof item==='object'&&!Array.isArray(item)&&favoriteIds.includes(String((item as Record<string,unknown>).canonicalRouteId))).map(item=>toRoute(item as Record<string,unknown>));
  if(favoriteRoutes.length!==favoriteIds.length)return null;
  const common=meta(now,String(registryData.registryId??SOURCE_ID));
  const prefecture=options.region===null?null:(coverage as Array<Record<string,unknown>>).find(item=>item.prefectureCode===options.region);
  const regionLabel=options.region===null?'全国（地域未指定）':typeof prefecture?.prefectureLabel==='string'?prefecture.prefectureLabel:null;
  if(!regionLabel)return null;
  const input={version:1,status:'out_of_coverage',attribution:ATTRIBUTION,revision:String(registryData.registryId??SOURCE_ID),staticRegistry:registryData,
    meta:common,nationwide:{events:emptyEvents,coverage,meta:common},region:{code:options.region,label:regionLabel,routes:regionRoutes,totalRoutes:options.region===null?null:routes.length,page:effectivePage,pageCount,meta:common},
    favoriteRoutes,favoriteEvents:emptyEvents,favoritesMeta:common};
  const payload=normalizeDailyTransit(input,now);if(!payload)return null;
  return {source:SOURCE_ID,observedAt:null,fetchedAt:isoSeconds(now),expiresAt:isoSeconds(new Date(now.getTime()+ENVELOPE_TTL_MS)),status:'partial',payload};
}
