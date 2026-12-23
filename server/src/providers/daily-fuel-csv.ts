import {isoSeconds,makeEnvelope,SourceError,type Envelope} from '../types.ts';
import {isIsoDate,type DailyFuelPayload,type DailySourceMeta,type DailyStatus} from './daily-life-contract.ts';
import {FUEL_ATTRIBUTION,FUEL_SOURCE_ID,FUEL_SOURCE_PAGE,normalizeDailyFuel} from './daily-fuel.ts';

export const FUEL_CACHE_SOURCE='fuel-retail-csv';
const COLUMNS=['レギュラー','ハイオク','軽油','灯油_店頭'] as const;
const PRODUCTS=['regular','premium','diesel','kerosene'] as const;
const LABELS=['レギュラー','ハイオク','軽油','灯油'] as const;
const UNITS=['円/L','円/L','円/L','円/18L'] as const;
const SCALES=[10,10,10,1] as const;
const PREFS=['全国','北海道','青森県','岩手県','宮城県','秋田県','山形県','福島県','茨城県','栃木県','群馬県','埼玉県','千葉県','東京都','神奈川県','新潟県','富山県','石川県','福井県','山梨県','長野県','岐阜県','静岡県','愛知県','三重県','滋賀県','京都府','大阪府','兵庫県','奈良県','和歌山県','鳥取県','島根県','岡山県','広島県','山口県','徳島県','香川県','愛媛県','高知県','福岡県','佐賀県','長崎県','熊本県','大分県','宮崎県','鹿児島県','沖縄県'];
type Packed={version:1;dates:string[];prefectures:string[];values:string;revision:string;meta:DailySourceMeta};
type RecordRow=Record<string,string>;

function parseRows(input:string):string[][]|null{
 const text=input.replace(/^\uFEFF/,''),rows:string[][]=[];let row:string[]=[],field='',quoted=false;
 for(let i=0;i<text.length;i++){const ch=text[i]!;if(quoted){if(ch==='"'&&text[i+1]==='"'){field+='"';i++;}else if(ch==='"')quoted=false;else field+=ch;continue;}
  if(ch==='"'){if(field)return null;quoted=true;}else if(ch===','){row.push(field);field='';}else if(ch==='\n'){row.push(field.replace(/\r$/,''));rows.push(row);row=[];field='';}else field+=ch;}
 if(quoted)return null;if(field||row.length){row.push(field.replace(/\r$/,''));rows.push(row);}
 return rows.length>1&&rows.every(item=>item.length===rows[0]!.length)?rows:null;
}
function records(text:string,keys:readonly string[]):RecordRow[]|null{
 const rows=parseRows(text);if(!rows)return null;const head=rows[0]!,indexes=keys.map(key=>head.indexOf(key));
 if(indexes.some(index=>index<0)||new Set(head).size!==head.length)return null;
 return rows.slice(1).map(row=>Object.fromEntries(keys.map((key,index)=>[key,row[indexes[index]!]!.trim()])));
}
async function getText(url:string,fetcher:typeof fetch,maxBytes:number):Promise<string>{
 const u=new URL(url);if(u.protocol!=='https:'||u.hostname!=='gasoline-kakaku.com')throw new Error('invalid fuel source');
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
 try{const response=await fetcher(u.href,{redirect:'manual',signal:controller.signal,headers:{Accept:'text/csv,text/plain'}});
  if(!response.ok){const raw=response.headers.get('Retry-After')??'0',wait=/^\d+$/.test(raw)?Number(raw):0;throw new SourceError(response.status,Math.min(86400,Math.max(0,wait)));}
  if(Number(response.headers.get('Content-Length'))>maxBytes||!response.body)throw new Error('invalid fuel body');
  const reader=response.body.getReader(),parts:Uint8Array[]=[];let size=0;for(;;){const part=await reader.read();if(part.done)break;size+=part.value.length;if(size>maxBytes){await reader.cancel();throw new Error('fuel body too large');}parts.push(part.value);}
  const bytes=new Uint8Array(size);let offset=0;for(const part of parts){bytes.set(part,offset);offset+=part.length;}return new TextDecoder('utf-8',{fatal:true}).decode(bytes);
 }finally{clearTimeout(timer);}
}
function amount(text:string,index:number):number|null{
 if(text==='')return null;if(!/^(?:0|[1-9]\d{0,3})(?:\.\d)?$/.test(text))throw new Error('invalid fuel amount');
 const value=Number(text),min=index===3?300:20,max=index===3?10000:500;if(value<min||value>max)throw new Error('fuel amount out of bounds');return Math.round(value*SCALES[index]!);
}
function yearRows(text:string):Map<string,number[][]>{
 const rows=records(text,['調査日','都道府県コード','都道府県名',...COLUMNS]);if(!rows)throw new Error('fuel csv schema mismatch');const grouped=new Map<string,number[][]>(),seenByDate=new Map<string,Set<number>>();
 for(const row of rows){const date=row['調査日']!,codeText=row['都道府県コード']!,code=Number(codeText);if(!isIsoDate(date)||!/^\d{2}$/.test(codeText)||code>47||PREFS[code]!==row['都道府県名'])throw new Error('fuel row geography mismatch');
  const day=grouped.get(date)??Array.from({length:48},()=>[0,0,0,0]),seen=seenByDate.get(date)??new Set<number>();if(seen.has(code))throw new Error('duplicate fuel row');seen.add(code);seenByDate.set(date,seen);day[code]=COLUMNS.map((column,index)=>amount(row[column]!,index)??0);grouped.set(date,day);}
 for(const seen of seenByDate.values())if(seen.size!==48)throw new Error('incomplete fuel geography');
 return grouped;
}
const encode=(bytes:Uint8Array)=>{let raw='';for(let i=0;i<bytes.length;i+=0x8000)raw+=String.fromCharCode(...bytes.subarray(i,Math.min(i+0x8000,bytes.length)));return btoa(raw);};
const decode=(value:string)=>{const raw=atob(value),bytes=new Uint8Array(raw.length);for(let i=0;i<raw.length;i++)bytes[i]=raw.charCodeAt(i);return bytes;};
function getValue(bytes:Uint8Array,date:number,region:number,product:number):number|null{const offset=((date*48+region)*4+product)*2,raw=bytes[offset]!|bytes[offset+1]!<<8;return raw?raw/SCALES[product]!:null;}
function validatePacked(value:unknown):Packed|null{if(!value||typeof value!=='object'||Array.isArray(value))return null;const row=value as Record<string,unknown>;
 if(row.version!==1||!Array.isArray(row.dates)||row.dates.length!==52||row.dates.some(date=>!isIsoDate(date))||!Array.isArray(row.prefectures)||row.prefectures.join('|')!==PREFS.join('|')||typeof row.values!=='string'||typeof row.revision!=='string'||!row.meta)return null;
 try{if(decode(row.values).length!==52*48*4*2)return null;}catch{return null;}return row as unknown as Packed;}
function safeMeta(now:Date,latest:string,status:DailyStatus,revision:string,first:string):DailySourceMeta{
 return {sourceId:FUEL_SOURCE_ID,attribution:FUEL_ATTRIBUTION,status,kind:'official_statistic',fetchedAt:isoSeconds(now),observedAt:`${latest}T00:00:00Z`,periodStart:first,periodEnd:latest,expiresAt:isoSeconds(new Date(now.getTime()+86400_000)),revision};
}
export async function fetchDailyFuel(now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<Packed>>{
 const page=await getText(FUEL_SOURCE_PAGE,fetcher,64*1024),published=page.match(/調査日\s*<time datetime="(\d{4}-\d{2}-\d{2})"[^>]*>[\s\S]*?<\/time>\s*・公表\s*<time datetime="(\d{4}-\d{2}-\d{2})"/);
 if(!published||!isIsoDate(published[1])||!isIsoDate(published[2])||published[2]!<published[1]!)throw new Error('fuel publication metadata missing');
 const surveyDate=published[1]!,publicationDate=published[2]!,jstToday=new Date(now.getTime()+9*3600_000).toISOString().slice(0,10);
 if(publicationDate>jstToday||Date.parse(`${surveyDate}T00:00:00Z`)>now.getTime())throw new Error('future fuel source metadata');
 const surveyYear=Number(surveyDate.slice(0,4)),sources=await Promise.all([surveyYear-1,surveyYear].map(item=>getText(`https://gasoline-kakaku.com/data/prefecture_weekly_${item}.csv`,fetcher,256*1024)));
 const all=new Map<string,number[][]>();for(const source of sources)for(const [date,rows]of yearRows(source)){if(all.has(date))throw new Error('duplicate fuel survey date');all.set(date,rows);}
 const dates=[...all.keys()].sort().slice(-52);if(dates.length!==52)throw new Error('fuel history incomplete');
 const date=dates[51]!;if(surveyDate!==date)throw new Error('fuel source publication date mismatch');
 const sorted=dates.map(item=>all.get(item)!);
 const bytes=new Uint8Array(52*48*4*2);let offset=0;for(const day of sorted)for(const region of day)for(const value of region){bytes[offset++]=value&255;bytes[offset++]=value>>8;}
 const revision=`fuel-${date}`,age=now.getTime()-Date.parse(`${date}T00:00:00Z`),status:DailyStatus=age<=14*86400_000?'fresh':'stale',meta={...safeMeta(now,date,status,revision,dates[0]!),issuedAt:`${publicationDate}T00:00:00Z`};
 const packed:Packed={version:1,dates,prefectures:PREFS,values:encode(bytes),revision,meta};if(new TextEncoder().encode(JSON.stringify(packed)).length>29_500)throw new Error('fuel cache too large');
 const envelope=makeEnvelope(FUEL_SOURCE_ID,`${date}T00:00:00Z`,now,86400,packed,status==='fresh'?'ok':'partial');if(new TextEncoder().encode(JSON.stringify(envelope)).length>30_000)throw new Error('fuel envelope too large');return envelope;
}
export function projectDailyFuel(envelope:Envelope<unknown>,prefecture:string|null,product:string|null,now:Date):Envelope<DailyFuelPayload>|null{
 const packed=validatePacked(envelope.payload);if(!packed)return null;const bytes=decode(packed.values),code=prefecture?Number(prefecture):0;
 if(code<0||code>47||prefecture!==null&&String(code).padStart(2,'0')!==prefecture)return null;
 const productIndex=Math.max(0,PRODUCTS.indexOf((product??'regular') as typeof PRODUCTS[number]));
 const dateIndex=packed.dates.length-1,meta={...packed.meta,status:envelope.status==='stale'?'stale' as const:packed.meta.status};
 const toProducts=(region:number)=>PRODUCTS.map((id,index)=>({product:id,label:LABELS[index]!,value:getValue(bytes,dateIndex,region,index),unit:UNITS[index]!}));
 const prefectureMeta=prefecture?meta:{...meta,status:'unknown' as const,reasonCode:'region_not_selected'};
 const input={status:meta.status,meta,prefecture:{code:prefecture,label:prefecture?PREFS[code]:null,meta:prefectureMeta},national:{products:toProducts(0),meta},products:prefecture?toProducts(code):PRODUCTS.map((id,index)=>({product:id,label:LABELS[index]!,value:null,unit:UNITS[index]!})),comparisonProduct:PRODUCTS[productIndex]!,prefectureComparison:PREFS.slice(1).map((label,index)=>({code:String(index+1).padStart(2,'0'),label,value:getValue(bytes,dateIndex,index+1,productIndex)})),history:prefecture?packed.dates.map((periodEnd,index)=>({periodEnd,value:getValue(bytes,index,code,productIndex)})):[]};
 const payload=normalizeDailyFuel(input,now);if(!payload)return null;return {...envelope,payload};
}
