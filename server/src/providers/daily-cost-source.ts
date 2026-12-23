import { isoSeconds,SourceError,type Envelope } from '../types.ts';
import { boundedText,isIsoDate,type DailyLifePayload,type DailySourceMeta } from './daily-life-contract.ts';
import { normalizeDailyCost } from './daily-cost.ts';
import { parseDailyXlsx,type DailyWorkbookSheet } from './daily-xlsx.ts';

const SOURCE_PAGE='https://www.maff.go.jp/j/seisan/ryutu/yasai/index.html';
const ATTRIBUTION='農林水産省「青果物卸売市場調査」、東京都中央卸売市場青果卸売会社協会。Pixovueで項目を選択・正規化。';
const SUPPORTED_ITEMS=new Set(['だいこん','にんじん','はくさい','キャベツ','ほうれんそう','ねぎ','ブロッコリー','レタス','きゅうり','なす','トマト','ピーマン','ばれいしょ','さといも','たまねぎ']);
export function isSupportedMaffVegetable(item:string):boolean{return SUPPORTED_ITEMS.has(item);}
type RawVegetableItem={name:string;values:Array<{date:string;value:number|null}>};
export type MaffVegetableTable={issuedAt:string|null;latestDate:string;items:RawVegetableItem[]};
function decodeHtml(value:string):string{return value.replace(/&amp;/g,'&').replace(/&quot;/g,'"').replace(/&#39;/g,"'").replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&#(\d+);/g,(_,n:string)=>String.fromCodePoint(Number(n)));}
export function discoverMaffVegetableWorkbookUrl(html:string):string|null{
  if(html.length>2_000_000)return null;
  const pattern=/<a\b([^>]*)>([\s\S]*?)<\/a\s*>/gi;
  for(const match of html.matchAll(pattern)){
    const hrefMatch=/\bhref\s*=\s*(?:"([^"]+)"|'([^']+)')/i.exec(match[1]!);
    const href=decodeHtml(hrefMatch?.[1]??hrefMatch?.[2]??'').trim();
    if(!href||!/(?:^|\/)attach\/xls\/index-\d+\.xlsx(?:[?#]|$)/i.test(href))continue;
    const label=decodeHtml(match[2]!.replace(/<[^>]*>/g,' ').replace(/\s+/g,' '));
    if(!/東京都中央卸売市場|指定野菜|価格動向/.test(label))continue;
    try{const url=new URL(href,SOURCE_PAGE);if(url.protocol==='https:'&&url.hostname==='www.maff.go.jp'&&/^\/j\/seisan\/ryutu\/yasai\/attach\/xls\/index-\d+\.xlsx$/.test(url.pathname))return url.href;}catch{}
  }
  return null;
}
function day(value:unknown):string|null{
  if(typeof value==='string'){
    if(isIsoDate(value))return value;
    const text=value as string;
    const match=/^(\d{4})[/-](\d{1,2})[/-](\d{1,2})$/.exec(text.trim());
    if(match){const date=`${match[1]}-${match[2]!.padStart(2,'0')}-${match[3]!.padStart(2,'0')}`;return isIsoDate(date)?date:null;}
  }
  return null;
}
function price(value:unknown):number|null{
  if(value===null||value===undefined||value==='')return null;
  if(typeof value==='number')return Number.isFinite(value)&&value>=0&&value<=100_000?Math.round(value*100)/100:null;
  if(typeof value!=='string')return null;
  const text=value.trim();if(!text||['—','―','-','…'].includes(text))return null;
  if(!/^\d{1,3}(?:,\d{3})*(?:\.\d+)?$|^\d+(?:\.\d+)?$/.test(text))return null;
  const parsed=Number(text.replace(/,/g,''));return Number.isFinite(parsed)&&parsed>=0&&parsed<=100_000?Math.round(parsed*100)/100:null;
}
function parsePriceTable(sheet:DailyWorkbookSheet,now:Date):MaffVegetableTable|null{
  if(sheet.name!=='価格動向'||sheet.rows.length<18)return null;
  const dateRow=sheet.rows[1],labelRow=sheet.rows[2];if(!dateRow||!labelRow)return null;
  const sourceDates:Array<{col:number;date:string}>=[];
  for(let dateCol=2;dateCol<Math.min(dateRow.length,160);dateCol++){
    const date=day(dateRow[dateCol]);if(!date)continue;
    // Workbooks vary between a price date cell and a merged date over a
    // price/ratio pair. Use the adjacent explicit price label where present.
    const priceColumn=(candidate:number)=>/^価格/.test(String(labelRow[candidate]??'').replace(/[\s　]/g,''));
    const col=priceColumn(dateCol)?dateCol:priceColumn(dateCol+1)?dateCol+1:priceColumn(dateCol-1)?dateCol-1:dateCol===2?2:-1;
    if(col<0)continue;
    sourceDates.push({col,date});
  }
  if(!sourceDates.length||sourceDates.length>62)return null;
  const todayJst=new Date(now.getTime()+9*3600_000).toISOString().slice(0,10);
  const ordered=sourceDates.filter(item=>item.date<=todayJst).sort((a,b)=>a.date.localeCompare(b.date));
  if(!ordered.length||ordered.some((item,index)=>index>0&&item.date===ordered[index-1]!.date))return null;
  const items:RawVegetableItem[]=[],seenItems=new Set<string>();
  for(let rowIndex=3;rowIndex<Math.min(sheet.rows.length,80);rowIndex++){
    const row=sheet.rows[rowIndex],name=boundedText(row?.[1],48);if(!name)continue;
    if(seenItems.has(name))continue;
    const values=ordered.map(({col,date})=>({date,value:price(row?.[col])}));
    if(values.some(item=>item.value!==null)){items.push({name,values});seenItems.add(name);}
  }
  if(items.length<6||items.length>50)return null;
  const latestDate=ordered.reduce((latest,item)=>item.date>latest?item.date:latest,'');
  return latestDate?{issuedAt:null,latestDate,items}:null;
}

export function parseMaffVegetableWorkbook(sheets:DailyWorkbookSheet[],now:Date):MaffVegetableTable|null{
  const sheet=sheets.find(item=>item.name==='価格動向');return sheet?parsePriceTable(sheet,now):null;
}

function meta(now:Date,table:MaffVegetableTable,issuedAt:string|null,status:'fresh'|'stale'):DailySourceMeta{
  return {sourceId:'maff-tokyo-central-vegetable-wholesale',attribution:ATTRIBUTION,status,kind:'official_statistic',fetchedAt:isoSeconds(now),
    observedAt:`${table.latestDate}T00:00:00Z`,issuedAt,periodStart:table.latestDate,periodEnd:table.latestDate,
    revision:`maff-daily-${table.latestDate}`,expiresAt:isoSeconds(new Date(now.getTime()+24*3600_000)),
    reasonCode:status==='stale'?'market_data_older_than_72h':null};
}

/** Public-source adapter for Tokyo wholesale vegetable series. Returns null when the official XLSX cannot be read. */
export async function fetchMaffVegetableWholesale(enabled:boolean,now:Date,fetcher:typeof fetch=fetch,
  selectedItem?:string):Promise<Envelope<DailyLifePayload>|null>{
  if(!enabled||selectedItem!==undefined&&!SUPPORTED_ITEMS.has(selectedItem))return null;
  try{
    const page=await fetcher(SOURCE_PAGE,{headers:{Accept:'text/html'},redirect:'manual'});
    if(page.status===429)throw new SourceError(429,Number(page.headers.get('Retry-After')??0)||0);
    if(!page.ok||!page.body)return null;
    const pageBytes=new Uint8Array(await page.arrayBuffer());if(pageBytes.length>2_000_000)return null;
    const workbookUrl=discoverMaffVegetableWorkbookUrl(new TextDecoder().decode(pageBytes));if(!workbookUrl)return null;
    const response=await fetcher(workbookUrl,{headers:{Accept:'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet, application/octet-stream'},redirect:'manual'});
    if(response.status===429)throw new SourceError(429,Number(response.headers.get('Retry-After')??0)||0);
    if(!response.ok||!response.body)return null;
    const size=Number(response.headers.get('content-length'));if(Number.isFinite(size)&&size>200_000)return null;
    const workbookBytes=new Uint8Array(await response.arrayBuffer());if(workbookBytes.length>200_000)return null;
    const table=parseMaffVegetableWorkbook(await parseDailyXlsx(workbookBytes),now);if(!table)return null;
    const age=now.getTime()-Date.parse(`${table.latestDate}T15:00:00+09:00`),state=age<=72*3600_000?'fresh':'stale';
    const sourceMeta=meta(now,table,response.headers.get('last-modified')?isoSeconds(new Date(response.headers.get('last-modified')!)):null,state);
    const points=table.items.map(item=>{
      const latest=[...item.values].reverse().find(entry=>entry.value!==null);if(!latest)return null;
      return {seriesId:`maff:tokyo-central:vegetable:${item.name}`,itemLabel:item.name,geographyId:'japan:tokyo-central-wholesale',geographyLabel:'東京都中央卸売市場（卸売）',value:latest.value,unit:'円/kg',frequency:'daily' as const,
        periodStart:latest.date,periodEnd:latest.date,surveyMethod:'青果物卸売市場調査（日別）：東京都中央卸売市場の卸売価格',meta:{...sourceMeta,observedAt:`${latest.date}T00:00:00Z`,periodStart:latest.date,periodEnd:latest.date}};
    }).filter((item):item is NonNullable<typeof item>=>item!==null);
    const selected=selectedItem?table.items.find(item=>item.name===selectedItem):table.items[0];if(!selected)return null;
    const selectedDefinition=points.find(item=>item.seriesId===`maff:tokyo-central:vegetable:${selected.name}`);if(!selectedDefinition)return null;
    const history=selected.values.filter(item=>item.value!==null).slice(-52).map(item=>({periodEnd:item.date,value:item.value}));
    const seriesCatalog=table.items.flatMap(item=>{
      const definition=points.find(point=>point.seriesId===`maff:tokyo-central:vegetable:${item.name}`);if(!definition)return[];
      return [{definition,history:item.values.filter(entry=>entry.value!==null).slice(-52).map(entry=>({periodEnd:entry.date,value:entry.value}))}];
    });
    const cards=points.slice(0,6);
    const normalized=normalizeDailyCost({status:state,attribution:ATTRIBUTION,revision:sourceMeta.revision,meta:sourceMeta,cards,
      selectedSeries:{seriesId:selectedDefinition.seriesId,definition:selectedDefinition,history},seriesCatalog,cpi:{series:[],selectedSeriesId:null,history:[]}},now);
    if(!normalized)return null;
    return {source:'maff-vegetable-wholesale',observedAt:`${table.latestDate}T00:00:00Z`,fetchedAt:isoSeconds(now),
      expiresAt:isoSeconds(new Date(now.getTime()+24*3600_000)),status:state==='fresh'?'ok':'partial',payload:normalized};
  }catch(error){if(error instanceof SourceError)throw error;return null;}
}
