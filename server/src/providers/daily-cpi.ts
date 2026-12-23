import {isoSeconds,makeEnvelope,SourceError,type Envelope} from '../types.ts';
import {boundedText,normalizeSourceMeta,objectValue,type DailyCpiPayload,type DailyCpiSeries,type DailyPricePoint,type DailySeriesHistoryPoint} from './daily-life-contract.ts';
import {normalizeDailyCost} from './daily-cost.ts';

const API='https://api.e-stat.go.jp/rest/3.0/app/json/getStatsData';
const STAT_ID='0004052037';
const ATTRIBUTION='総務省統計局「消費者物価指数（2025年基準）」、e-Stat。';
export const CPI_SERIES=[
 {cat:'0001',id:'estat:cpi:2025:overall',label:'総合'},
 {cat:'0161',id:'estat:cpi:2025:excluding-fresh-food',label:'生鮮食品を除く総合'},
 {cat:'0002',id:'estat:cpi:2025:food',label:'食料'},
 {cat:'0004',id:'estat:cpi:2025:rice',label:'米類'},
 {cat:'0054',id:'estat:cpi:2025:utilities-water',label:'光熱・水道'},
 {cat:'0178',id:'estat:cpi:2025:excluding-fresh-food-energy',label:'生鮮食品及びエネルギーを除く総合'},
] as const;
const categories=new Set<string>(CPI_SERIES.map(series=>series.cat));
type StatRow={tab:string;cat:string;time:string;value:number};
const str=(value:unknown):string|null=>typeof value==='string'||typeof value==='number'?String(value):null;
function monthDate(code:string):string|null{
 if(!/^\d{10}$/.test(code))return null;const year=code.slice(0,4),month=code.slice(6,8);
 if(code.slice(4,6)!=='00'||code.slice(8)!==month||Number(month)<1||Number(month)>12)return null;
 return `${year}-${month}-01`;
}
const endOfMonth=(first:string)=>new Date(Date.UTC(Number(first.slice(0,4)),Number(first.slice(5,7)),0)).toISOString().slice(0,10);

export function parseEstatCpi(input:unknown,now:Date):DailyCpiPayload|null{
 const root=objectValue(input),response=objectValue(root?.GET_STATS_DATA),result=objectValue(response?.RESULT),inf=objectValue(objectValue(response?.STATISTICAL_DATA)?.DATA_INF),values=inf?.VALUE;
 if(!root||String(result?.STATUS)!=='0'||!Array.isArray(values)||values.length>2000)return null;
 const tableInf=objectValue(objectValue(response?.STATISTICAL_DATA)?.TABLE_INF);
 const opened=str(tableInf?.OPEN_DATE),issuedAt=opened&&/^\d{4}-\d{2}-\d{2}$/.test(opened)?`${opened}T00:00:00Z`:undefined;
 const rows:StatRow[]=[];
 for(const raw of values){const row=objectValue(raw);if(!row)continue;const tab=str(row['@tab']),cat=str(row['@cat01']),time=str(row['@time']),area=str(row['@area']),rawValue=row['$'];
  if((typeof rawValue!=='number'&&typeof rawValue!=='string')||String(rawValue).trim()==='')continue;const value=Number(rawValue);
  if(!tab||!cat||!time||!['1','3'].includes(tab)||!categories.has(cat)||area!=='00000'||!Number.isFinite(value)||Math.abs(value)>1000||(tab==='1'&&value<0))continue;
  const first=monthDate(time);if(!first||first>now.toISOString().slice(0,10))continue;rows.push({tab,cat,time,value});}
 const unique=new Map<string,StatRow>();for(const row of rows){const key=`${row.tab}/${row.cat}/${row.time}`,prior=unique.get(key);if(prior&&prior.value!==row.value)return null;unique.set(key,row);}
 const clean=[...unique.values()],dates=[...new Set(clean.filter(row=>row.tab==='1').map(row=>row.time))].sort();if(!dates.length)return null;const latest=dates.at(-1)!;
 const seriesCatalog:DailyCpiSeries[]=[];
 for(const spec of CPI_SERIES){const history:DailySeriesHistoryPoint[]=dates.flatMap(time=>{const observation=clean.find(row=>row.tab==='1'&&row.cat===spec.cat&&row.time===time);if(!observation)return[];const yoy=clean.find(row=>row.tab==='3'&&row.cat===spec.cat&&row.time===time)?.value??null;return[{periodEnd:endOfMonth(monthDate(time)!),value:observation.value,yearOverYearPct:yoy}];}).slice(-24);
  if(!history.length)continue;const current=history.at(-1)!,periodStart=current.periodEnd.slice(0,7)+'-01';
  const age=now.getTime()-Date.parse(`${current.periodEnd}T15:00:00+09:00`),status=age<=50*86400000?'fresh' as const:'stale' as const;
  const meta={sourceId:'estat-cpi-2025',attribution:ATTRIBUTION,status,kind:'official_statistic' as const,fetchedAt:isoSeconds(now),observedAt:`${current.periodEnd}T00:00:00Z`,...(issuedAt?{issuedAt}:{}),periodStart,periodEnd:current.periodEnd,expiresAt:isoSeconds(new Date(now.getTime()+86400000)),revision:`estat-${STAT_ID}-${latest}`};
  const definition:DailyPricePoint={seriesId:spec.id,itemLabel:spec.label,geographyId:'japan:national',geographyLabel:'全国',value:current.value,unit:'2025年=100',frequency:'monthly',periodStart,periodEnd:current.periodEnd,surveyMethod:'消費者物価指数（2025年基準）',baseYear:2025,yearOverYearPct:current.yearOverYearPct,meta};seriesCatalog.push({definition,history});}
 if(!seriesCatalog.length)return null;const meta=seriesCatalog[0]!.definition.meta;
 const status=seriesCatalog.length===CPI_SERIES.length&&meta.status==='fresh'?'fresh' as const:'stale' as const;
 return{version:1,status,attribution:ATTRIBUTION,revision:meta.revision,seriesCatalog,meta:{...meta,status}};
}

export function normalizeDailyCpi(value:unknown,now:Date):DailyCpiPayload|null{
 const row=objectValue(value),meta=normalizeSourceMeta(row?.meta,now);if(!row||!meta||!Array.isArray(row.seriesCatalog)||row.seriesCatalog.length>6)return null;
 const seriesCatalog:DailyCpiSeries[]=[],seen=new Set<string>();
 for(const candidate of row.seriesCatalog){const entry=objectValue(candidate),definition=objectValue(entry?.definition),history=entry?.history;if(!entry||!definition||!Array.isArray(history))return null;
  const id=boundedText(definition.seriesId,96);if(!id||seen.has(id)||!CPI_SERIES.some(spec=>spec.id===id))return null;seen.add(id);
  if(history.length>24||history.some(raw=>{const point=objectValue(raw);if(!point||typeof point.periodEnd!=='string'||!/^\d{4}-\d{2}-\d{2}$/.test(point.periodEnd)||!Number.isFinite(Date.parse(`${point.periodEnd}T00:00:00Z`)))return true;const amount=point.value;if(amount!==null&&(typeof amount!=='number'||!Number.isFinite(amount)||amount<0||amount>1e9))return true;const yoy=point.yearOverYearPct;return yoy!==undefined&&yoy!==null&&(typeof yoy!=='number'||!Number.isFinite(yoy)||yoy < -1000||yoy>1000);} ))return null;
  const normalized=normalizeDailyCost({status:meta.status,meta,cards:[],selectedSeries:null,cpi:{series:[definition],selectedSeriesId:id,history}},now);
  if(!normalized?.cpi.series[0])return null;seriesCatalog.push({definition:normalized.cpi.series[0],history:normalized.cpi.history});}
 if(!seriesCatalog.length||new TextEncoder().encode(JSON.stringify({seriesCatalog,meta})).byteLength>28_000)return null;
 return{version:1,status:meta.status,attribution:meta.attribution,revision:meta.revision,seriesCatalog,meta};
}

export async function fetchEstatCpi(enabled:boolean,appId:string|undefined,now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<DailyCpiPayload>|null>{
 if(!enabled||!appId||appId.length>128)return null;
 const year=now.toISOString().slice(0,4),month=now.toISOString().slice(5,7),url=new URL(API);
 url.searchParams.set('appId',appId);url.searchParams.set('statsDataId',STAT_ID);url.searchParams.set('cdTab','1,3');url.searchParams.set('cdArea','00000');url.searchParams.set('cdCat01',CPI_SERIES.map(item=>item.cat).join(','));url.searchParams.set('cdTimeFrom','2025000101');url.searchParams.set('cdTimeTo',`${year}00${month}${month}`);url.searchParams.set('limit','2000');url.searchParams.set('lang','J');
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
 try{const response=await fetcher(url,{headers:{Accept:'application/json'},redirect:'manual',signal:controller.signal});
  if(response.status===429){const retry=Number(response.headers.get('Retry-After')??0);throw new SourceError(429,Number.isFinite(retry)?Math.min(86400,Math.max(0,retry)):0);}
  if(!response.ok||!response.body)return null;const contentLength=Number(response.headers.get('content-length'));if(Number.isFinite(contentLength)&&contentLength>180_000)return null;
  const reader=response.body.getReader(),chunks:Uint8Array[]=[];let length=0;for(;;){const {done,value}=await reader.read();if(done)break;length+=value.byteLength;if(length>180_000){await reader.cancel();return null;}chunks.push(value);}
  const bytes=new Uint8Array(length);let offset=0;for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.length;}
  const payload=normalizeDailyCpi(parseEstatCpi(JSON.parse(new TextDecoder().decode(bytes)),now),now);if(!payload?.meta.observedAt)return null;
  return makeEnvelope('estat-cpi',payload.meta.observedAt,now,86400,payload,payload.status==='fresh'?'ok':'partial');
 }catch(error){if(error instanceof SourceError)throw error;return null;}finally{clearTimeout(timer);}
}
