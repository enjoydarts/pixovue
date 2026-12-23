import { boundedText,boundedArray,finiteValue,isIsoDate,normalizeSourceMeta,objectValue,type DailyFuelPayload,type DailyFuelPoint,type DailyProductId,type DailyStatus } from './daily-life-contract.ts';

const PRODUCT_IDS:DailyProductId[]=['regular','premium','diesel','kerosene'];
const LABELS:Record<DailyProductId,string>={regular:'レギュラー',premium:'ハイオク',diesel:'軽油',kerosene:'灯油'};
const PRODUCT_UNITS:Record<DailyProductId,Set<string>>={regular:new Set(['円/L']),premium:new Set(['円/L']),diesel:new Set(['円/L']),kerosene:new Set(['円/18L','円/L'])};
const statuses=new Set<DailyStatus>(['fresh','stale','unavailable','disabled','out_of_coverage','out_of_season','unknown']);
export const FUEL_SOURCE_ID='fuel-retail-csv';
export const FUEL_ATTRIBUTION='ガソリン価格.com（資源エネルギー庁「石油製品価格調査」にもとづく集計） CC BY 4.0 https://gasoline-kakaku.com/data/';
export const FUEL_SOURCE_PAGE='https://gasoline-kakaku.com/data/';
const status=(value:unknown):DailyStatus=>typeof value==='string'&&statuses.has(value as DailyStatus)?value as DailyStatus:'unknown';
const prefectureCode=(value:unknown):string|null=>typeof value==='string'&&/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(value)?value:null;
function product(value:unknown):DailyFuelPoint|null{
  const row=objectValue(value);if(!row||!PRODUCT_IDS.includes(row.product as DailyProductId))return null;
  const id=row.product as DailyProductId,unit=boundedText(row.unit,16);
  if(!unit||!PRODUCT_UNITS[id].has(unit))return null;
  const raw=row.value;const amount=raw===null?null:finiteValue(raw,unit==='円/18L'?300:20,unit==='円/18L'?10_000:500);
  if(raw!==null&&amount===null)return null;
  return {product:id,label:boundedText(row.label,32)??LABELS[id],value:amount===null?null:Math.round(amount*10)/10,unit};
}
function products(value:unknown):DailyFuelPoint[]{
  const found=new Map<DailyProductId,DailyFuelPoint>();
  for(const row of boundedArray(value,8,product))if(!found.has(row.product))found.set(row.product,row);
  return PRODUCT_IDS.flatMap(id=>found.has(id)?[found.get(id)!]:[]);
}

/** Validates already parsed EIA weekly data; it never guesses spreadsheet column positions or missing cells. */
export function normalizeDailyFuel(value:unknown,now:Date):DailyFuelPayload|null{
  const row=objectValue(value);if(!row)return null;
  const meta=normalizeSourceMeta(row.meta,now),prefecture=objectValue(row.prefecture),national=objectValue(row.national);
  const prefectureMeta=normalizeSourceMeta(prefecture?.meta,now),nationalMeta=normalizeSourceMeta(national?.meta,now);
  if(!meta||!prefecture||!national||!prefectureMeta||!nationalMeta)return null;
  const pcode=prefectureCode(prefecture.code),plabel=prefecture.code===null?null:boundedText(prefecture.label,32);
  if(prefecture.code!==null&&(!pcode||!plabel))return null;
  const nationalProducts=products(national.products),currentProducts=products(row.products);
  const comparisonProduct=PRODUCT_IDS.includes(row.comparisonProduct as DailyProductId)?row.comparisonProduct as DailyProductId:'regular';
  const comparisonUnit=currentProducts.find(item=>item.product===comparisonProduct)?.unit??nationalProducts.find(item=>item.product===comparisonProduct)?.unit??'円/L';
  const comparisonMinimum=comparisonUnit==='円/18L'?300:20,comparisonMaximum=comparisonUnit==='円/18L'?10_000:500;
  const seen=new Set<string>();const prefectureComparison:Array<{code:string;label:string;value:number|null}>=[];
  for(const item of boundedArray(row.prefectureComparison,47,item=>{
    const value=objectValue(item);if(!value)return null;const code=prefectureCode(value.code),label=boundedText(value.label,32);
    const raw=value.value,amount=raw===null?null:finiteValue(raw,comparisonMinimum,comparisonMaximum);
    if(!code||!label||(raw!==null&&amount===null))return null;
    return {code,label,value:amount===null?null:Math.round(amount*10)/10};
  }))if(!seen.has(item.code)){seen.add(item.code);prefectureComparison.push(item);}
  const historyUnit=comparisonUnit;
  const histories=boundedArray(row.history,104,item=>{
    const value=objectValue(item),periodEnd=value?.periodEnd,amount=value?.value;
    if(!value||!isIsoDate(periodEnd))return null;
    const numeric=amount===null?null:finiteValue(amount,historyUnit==='円/18L'?300:20,historyUnit==='円/18L'?10_000:500);if(amount!==null&&numeric===null)return null;
    return {periodEnd,value:numeric===null?null:Math.round(numeric*10)/10};
  }).sort((a,b)=>a.periodEnd.localeCompare(b.periodEnd)).filter((item,index,array)=>index===array.length-1||item.periodEnd!==array[index+1]!.periodEnd).slice(-52);
  const result:DailyFuelPayload={version:1,status:status(row.status),attribution:meta.attribution,revision:meta.revision,
    prefecture:{code:pcode,label:plabel,meta:prefectureMeta},national:{products:nationalProducts,meta:nationalMeta},products:currentProducts,
    prefectureComparison,comparisonProduct,history:histories,meta};
  if(new TextEncoder().encode(JSON.stringify(result)).byteLength>28_000)return null;
  return result;
}
