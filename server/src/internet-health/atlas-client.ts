import { REGISTRY, validateMeasurementMetadata, type Measurement } from './registry.ts';

const ORIGIN='https://atlas.ripe.net';
const BASE='/api/v2';
const MAX_RESPONSE_BYTES=2*1024*1024;
const MAX_TICK_BYTES=32*1024*1024;
const limits={registry:2,metadata:4,measurements:18} as const;
type Category=keyof typeof limits;

export class AtlasHttpError extends Error {
  readonly status:number;
  readonly retryAfterSeconds:number;
  constructor(status:number,retryAfterSeconds=0){
    super(`RIPE Atlas HTTP ${status}`);
    this.status=status;this.retryAfterSeconds=retryAfterSeconds;
  }
}
export class AtlasBudgetError extends Error {}

function positiveIds(value:string|null,max=100):boolean {
  if(!value)return false;
  const ids=value.split(',');
  return ids.length<=max && new Set(ids).size===ids.length && ids.every(id=>/^[1-9]\d{0,11}$/.test(id)&&Number.isSafeInteger(Number(id)));
}
function allowedUrl(path:string):{url:URL,category:Category} {
  let url:URL;
  if(path.startsWith('https://'))url=new URL(path);
  else if(path.startsWith('/api/v2/'))url=new URL(path,ORIGIN);
  else if(path.startsWith('/')&&!path.startsWith('//'))url=new URL(BASE+path,ORIGIN);
  else throw new Error('invalid Atlas path');
  if(url.origin!==ORIGIN||url.username||url.password||url.hash||url.href.length>1800)throw new Error('invalid Atlas URL');
  const parts=/^\/api\/v2\/measurements\/(\d+)\/(latest\/)?$/.exec(url.pathname);
  const keys=[...url.searchParams.keys()];
  if(new Set(keys).size!==keys.length)throw new Error('duplicate Atlas query');
  if(parts){
    const id=Number(parts[1]);
    if(!REGISTRY.some(item=>item.id===id)||String(id)!==parts[1])throw new Error('unknown Atlas measurement');
    if(!parts[2]){
      if(keys.length)throw new Error('invalid Atlas registry query');
      return {url,category:'registry'};
    }
    const versions=url.searchParams.get('versions');
    if(keys.length!==4||!keys.every(key=>['probe_ids','versions','lookback_days','public_only'].includes(key))||
       !positiveIds(url.searchParams.get('probe_ids'))||!versions||! /^(?:[1-9]|10)$/.test(versions)||
       url.searchParams.get('lookback_days')!=='1'||url.searchParams.get('public_only')!=='true')throw new Error('invalid Atlas latest query');
    return {url,category:'measurements'};
  }
  if(url.pathname!==`${BASE}/probes/`)throw new Error('invalid Atlas resource');
  if(!keys.every(key=>['country_code','country_code__in','page_size','page','id__in','is_public','status'].includes(key)))throw new Error('invalid Atlas probe query');
  const country=url.searchParams.get('country_code'),countries=url.searchParams.get('country_code__in'),ids=url.searchParams.get('id__in');
  const pageSize=url.searchParams.get('page_size'),page=url.searchParams.get('page');
  const countryList=countries?.split(',')??[];
  if(Number(country!==null)+Number(countries!==null)+Number(ids!==null)!==1||
     (country!==null&&!/^[A-Z]{2}$/.test(country))||(countries!==null&&(countryList.length<1||countryList.length>12||new Set(countryList).size!==countryList.length||countryList.some(item=>!/^[A-Z]{2}$/.test(item))))||
     (ids!==null&&!positiveIds(ids))||
     !pageSize||!/^\d{1,3}$/.test(pageSize)||Number(pageSize)<1||Number(pageSize)>500||
     (page!==null&&(!/^[1-9]\d{0,5}$/.test(page)))||
     (url.searchParams.has('is_public')&&url.searchParams.get('is_public')!=='true')||
     (url.searchParams.has('status')&&url.searchParams.get('status')!=='1'))throw new Error('invalid Atlas probe filter');
  return {url,category:'metadata'};
}

export class AtlasClient {
  private readonly fetcher:typeof fetch;
  private readonly timeoutMs:number;
  private readonly clock:()=>number;
  private readonly deadline:number;
  private readonly categoryCalls:Record<Category,number>={registry:0,metadata:0,measurements:0};
  private bytes=0;
  private active=0;
  private readonly queued:Array<()=>void>=[];
  constructor(fetcher:typeof fetch,timeoutMs=8_000,clock:()=>number=Date.now,deadline=Infinity){
    this.fetcher=fetcher;this.timeoutMs=timeoutMs;this.clock=clock;this.deadline=deadline;
  }
  get usage(){return {calls:this.categoryCalls.registry+this.categoryCalls.metadata+this.categoryCalls.measurements,bytes:this.bytes};}
  private async slot():Promise<()=>void>{
    if(this.active<2)this.active++;
    else await new Promise<void>(resolve=>this.queued.push(resolve));
    return ()=>{const next=this.queued.shift();if(next)next();else this.active--;};
  }
  async get(path:string):Promise<unknown>{
    const {url,category}=allowedUrl(path);
    if(this.categoryCalls[category]>=limits[category]||this.bytes>=MAX_TICK_BYTES||this.clock()>=this.deadline)throw new AtlasBudgetError('Atlas tick budget exceeded');
    this.categoryCalls[category]++;
    const release=await this.slot();
    const abort=new AbortController();
    const timer=setTimeout(()=>abort.abort(),Math.max(0,Math.min(this.timeoutMs,this.deadline-this.clock())));
    try{
      if(this.bytes>=MAX_TICK_BYTES||this.clock()>=this.deadline)throw new AtlasBudgetError('Atlas tick budget exceeded');
      // Workers' native fetch is a host function and must retain its global receiver.
      const response=await Reflect.apply(this.fetcher,globalThis,[url.href,
        {method:'GET',redirect:'manual',signal:abort.signal,headers:{Accept:'application/json'}}]);
      if(response.status>=300&&response.status<400)throw new Error('Atlas redirect rejected');
      if(!response.ok){
        const raw=response.headers.get('Retry-After')??'';
        const retry=/^\d+$/.test(raw)?Number(raw):Math.ceil((Date.parse(raw)-this.clock())/1000);
        throw new AtlasHttpError(response.status,Number.isFinite(retry)?Math.max(0,retry):0);
      }
      const length=response.headers.get('Content-Length');
      if((length!==null&&(!/^\d+$/.test(length)||Number(length)>MAX_RESPONSE_BYTES))||!response.body){
        await response.body?.cancel();throw new AtlasBudgetError('Atlas response too large');
      }
      const reader=response.body.getReader(),chunks:Uint8Array[]=[];
      let count=0;
      for(;;){
        const {done,value}=await reader.read();
        if(done)break;
        count+=value.byteLength;this.bytes+=value.byteLength;
        if(count>MAX_RESPONSE_BYTES||this.bytes>MAX_TICK_BYTES){
          await reader.cancel();throw new AtlasBudgetError('Atlas byte budget exceeded');
        }
        chunks.push(value);
      }
      const body=new Uint8Array(count);
      let offset=0;
      for(const chunk of chunks){body.set(chunk,offset);offset+=chunk.byteLength;}
      return JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(body));
    }finally{clearTimeout(timer);release();}
  }
  async preflight(measurement:Measurement):Promise<boolean>{
    return validateMeasurementMetadata(await this.get(`/measurements/${measurement.id}/`),measurement);
  }
}
