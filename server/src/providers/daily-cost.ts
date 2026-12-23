import { boundedArray,boundedText,finiteValue,isIsoDate,normalizeSourceMeta,objectValue,type DailyCostPayload,type DailyPricePoint,type DailyStatus } from './daily-life-contract.ts';

const statuses=new Set<DailyStatus>(['fresh','stale','unavailable','disabled','out_of_coverage','out_of_season','unknown']);
const dailyStatus=(value:unknown):DailyStatus=>typeof value==='string'&&statuses.has(value as DailyStatus)?value as DailyStatus:'unknown';
function point(value:unknown,now:Date):DailyPricePoint|null{
  const row=objectValue(value);if(!row)return null;
  const meta=normalizeSourceMeta(row.meta,now),seriesId=boundedText(row.seriesId,96),itemLabel=boundedText(row.itemLabel,64),
    geographyId=boundedText(row.geographyId,48),geographyLabel=boundedText(row.geographyLabel,64),unit=boundedText(row.unit,24),
    surveyMethod=boundedText(row.surveyMethod,64);
  if(!meta||!seriesId||!itemLabel||!geographyId||!geographyLabel||!unit||!surveyMethod||
      (row.frequency!=='daily'&&row.frequency!=='weekly'&&row.frequency!=='monthly')||!isIsoDate(row.periodStart)||!isIsoDate(row.periodEnd)||row.periodStart>row.periodEnd)return null;
  const amount=row.value===null?null:finiteValue(row.value,0,1e9);if(row.value!==null&&amount===null)return null;
  const baseYear=row.baseYear;
  if(baseYear!==undefined&&(typeof baseYear!=='number'||!Number.isInteger(baseYear)||baseYear<1900||baseYear>2200))return null;
  const yoy=row.yearOverYearPct===undefined||row.yearOverYearPct===null?null:finiteValue(row.yearOverYearPct,-1000,1000);
  if(row.yearOverYearPct!==undefined&&row.yearOverYearPct!==null&&yoy===null)return null;
  return {seriesId,itemLabel,geographyId,geographyLabel,value:amount===null?null:Math.round(amount*1000)/1000,unit,
    frequency:row.frequency,periodStart:row.periodStart,periodEnd:row.periodEnd,surveyMethod,...(baseYear===undefined?{}:{baseYear}),yearOverYearPct:yoy===null?null:Math.round(yoy*1000)/1000,meta};
}
function points(value:unknown,limit:number,now:Date):DailyPricePoint[]{
  const seen=new Set<string>();return boundedArray(value,limit,item=>point(item,now)).filter(item=>{
    const key=`${item.seriesId}\0${item.geographyId}\0${item.periodEnd}`;if(seen.has(key))return false;seen.add(key);return true;
  }).sort((a,b)=>a.periodEnd.localeCompare(b.periodEnd));
}
function seriesHistory(value:unknown,limit:number):Array<{periodEnd:string;value:number|null;yearOverYearPct:number|null}>{
  return boundedArray(value,Math.min(120,limit*2),item=>{
    const row=objectValue(item);if(!row||!isIsoDate(row.periodEnd))return null;
    const amount=row.value===null?null:finiteValue(row.value,0,1e9);if(row.value!==null&&amount===null)return null;
    const yoy=row.yearOverYearPct===undefined||row.yearOverYearPct===null?null:finiteValue(row.yearOverYearPct,-1000,1000);
    if(row.yearOverYearPct!==undefined&&row.yearOverYearPct!==null&&yoy===null)return null;
    return {periodEnd:row.periodEnd,value:amount===null?null:Math.round(amount*1000)/1000,yearOverYearPct:yoy===null?null:Math.round(yoy*1000)/1000};
  }).filter((item,index,all)=>all.findIndex(other=>other.periodEnd===item.periodEnd)===index).sort((a,b)=>a.periodEnd.localeCompare(b.periodEnd)).slice(-limit);
}

/** Sanitizes selected official price/statistic points without joining unlike series. */
export function normalizeDailyCost(value:unknown,now:Date):DailyCostPayload|null{
  const row=objectValue(value),meta=normalizeSourceMeta(objectValue(value)?.meta,now);if(!row||!meta)return null;
  const selected=objectValue(row.selectedSeries),selectedId=selected?boundedText(selected.seriesId,96):null;
  if(selected&&!selectedId)return null;
  const cards=points(row.cards,6,now);
  const selectedDefinition=selected?point(selected.definition,now)??cards.find(item=>item.seriesId===selectedId)??null:null;
  if(selected&&!selectedDefinition)return null;
  const selectedHistory=selected?seriesHistory(selected.history,52):[];
  const cpi=objectValue(row.cpi);if(!cpi)return null;
  const cpiSeries=points(cpi.series,6,now),cpiSelectedId=cpi.selectedSeriesId===null||cpi.selectedSeriesId===undefined?cpiSeries[0]?.seriesId??null:boundedText(cpi.selectedSeriesId,96);
  if(cpi.selectedSeriesId!==null&&cpi.selectedSeriesId!==undefined&&!cpiSelectedId||cpiSelectedId!==null&&!cpiSeries.some(item=>item.seriesId===cpiSelectedId))return null;
  const seriesCatalog=boundedArray(row.seriesCatalog,15,item=>{const entry=objectValue(item),definition=point(entry?.definition,now);if(!entry||!definition)return null;return {definition,history:seriesHistory(entry.history,52)};});
  if(seriesCatalog.length&&new Set(seriesCatalog.map(item=>item.definition.seriesId)).size!==seriesCatalog.length)return null;
  const result:DailyCostPayload={version:1,status:dailyStatus(row.status),attribution:meta.attribution,revision:meta.revision,
    cards,selectedSeries:selected?{definition:selectedDefinition!,history:selectedHistory}:null,
    cpi:{series:cpiSeries,selectedSeriesId:cpiSelectedId,history:seriesHistory(cpi.history,24)},meta,...(seriesCatalog.length?{seriesCatalog}:{})};
  if(new TextEncoder().encode(JSON.stringify(result)).byteLength>28_000)return null;
  return result;
}
