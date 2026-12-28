import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { readScopedScene } from '../scoped-cache.ts';
import { isoSeconds, makeEnvelope, SourceError, unavailable } from '../types.ts';
import { cacheArtworkImage } from './assets.ts';
import {
  galleryDescription, galleryProviderIds, gallerySearchPage, galleryText, galleryThemes, galleryUrl, normalizeArtwork, selectArtwork, sha256Hex, workKey,
  type GalleryArtwork, type GalleryCandidate, type GalleryProvider, type GalleryQuery, type GallerySelection, type GalleryTheme,
} from './model.ts';
import { galleryProviders } from './providers.ts';
import { localizeArtwork, type GalleryLocalizationEnv } from './localize.ts';
import { galleryDetailArtwork } from './qr.ts';
import { restoreGalleryWork, saveGalleryWork } from './work-sources.ts';

import { getMasterpieceWork, listMasterpieceWorks } from './masterpieces-registry.ts';
import { dedupeApprovedAliases, masterpiecesCapability, masterpiecesExhibition, masterpieceProviderAllowed, selectMasterpieces } from './masterpieces-catalog.ts';

export const gallerySource='gallery';
const catalogLifetime=3600;
const maxCatalogItems=6;
const maxRefreshesPerDay=28;
const maxDiscoveryRequests=26;
const maxOutboundRequests=36;
const discoveryBudgets:Readonly<Record<string,number>>={
  met:7,rijksmuseum:6,smithsonian:6,'japan-search':2,ndl:2,
};
const artCollections=new Set(['aic','met','cleveland','rijksmuseum']);

export type GalleryEnv=GalleryLocalizationEnv&{
  DB?:D1Database; GALLERY_IMAGES?:R2Bucket; PIXOVUE_GALLERY_ENABLED?:string;
  PIXOVUE_GALLERY_MASTERPIECES_ENABLED?:string; PIXOVUE_GALLERY_WIKIMEDIA_ENABLED?:string;
  PIXOVUE_GALLERY_SOFTWARE_JPEG?:string; PIXOVUE_GALLERY_NDL_ENABLED?:string;
  GALLERY_EUROPEANA_API_KEY?:string; GALLERY_SMITHSONIAN_API_KEY?:string; PIXOVUE_GALLERY_EXHIBITIONS?:string;
};
type Exhibition={id:string;title:string;theme:GalleryTheme;providers?:string[];start?:string;end?:string;query:Omit<GalleryQuery,'theme'|'limit'|'page'>};
export type GalleryRequest={masterpieces?:boolean;wikimedia?:boolean;longDescription?:boolean;skip?:string[];theme:GallerySelection;providers:string[];exhibition?:string;artwork?:string;detail:boolean;translate:boolean;ai:boolean};
export type GalleryCatalog={descriptionLong?:string;descriptionLongAi?:boolean;artworks:GalleryArtwork[];exhibitions:{id:string;title:string}[]};
type ProviderStats={retry_at:number;failures:number};

export function gallerySelection(params:URLSearchParams,rotation=false):GalleryRequest|null {
  const keys=['theme','providers','exhibition','artwork','detail','translate','ai'];
  if(rotation)keys.push('skip','caps','wikimedia');
  const skip=params.get('skip');
  if(skip!==null&&(!/^(?:[a-f0-9]{4}){1,38}$/u.test(skip)||params.has('artwork')))return null;
  if([...params.keys()].some(key=>!keys.includes(key)||params.getAll(key).length!==1))return null;
  const theme=(params.get('theme')??'mixed') as GallerySelection;
  if(theme!=='mixed'&&!galleryThemes.includes(theme))return null;
  const providers=params.get('providers')?.split(',')??[];
  if(providers.some(p=>!(galleryProviderIds as readonly string[]).includes(p))||new Set(providers).size!==providers.length)return null;
  const exhibition=params.get('exhibition')??undefined,artwork=params.get('artwork')??undefined;
  if(exhibition!==undefined&&!/^[a-z0-9-]{1,40}$/u.test(exhibition))return null;
  if(artwork!==undefined&&!/^[a-f0-9]{64}$/u.test(artwork))return null;
  const capability=params.get('caps');
  if(capability!==null&&capability!==masterpiecesCapability)return null;
  const wikimedia=params.get('wikimedia');
  if(wikimedia!==null&&(wikimedia!=='1'||capability!==masterpiecesCapability||
    providers.length!==galleryProviderIds.length||(!artwork&&exhibition!==masterpiecesExhibition.id)))return null;
  const detail=params.get('detail');
  if(detail!==null&&(!artwork||detail!=='1'))return null;
  for(const key of ['translate','ai'])if(params.has(key)&&!['0','1'].includes(params.get(key)!))return null;
  return {...(capability?{masterpieces:true}:{}),...(wikimedia?{wikimedia:true}:{}),...(rotation&&detail==='1'?{longDescription:true}:{}),...(skip?{skip:skip.match(/.{4}/gu)!}:{}),theme,providers:providers.sort(),exhibition,artwork,detail:detail==='1',
    translate:params.get('translate')!=='0',ai:params.get('ai')==='1'};
}

export function exhibitions(raw:string|undefined,now:Date):Exhibition[]{
  if(!raw||raw.length>12000)return [];
  try{
    const data:unknown=JSON.parse(raw);
    if(!Array.isArray(data))return [];
    const day=now.toISOString().slice(0,10),ids=new Set<string>();
    const date=(value:unknown)=>value===undefined||typeof value==='string'&&/^\d{4}-\d{2}-\d{2}$/u.test(value)&&Number.isFinite(Date.parse(value));
    const year=(n:unknown)=>typeof n==='number'&&Number.isInteger(n)&&n>=-10000&&n<=2100;
    return data.slice(0,8).flatMap(row=>{
      const title=galleryText(row?.title,80);
      if(!title||typeof row?.id!=='string'||!/^[a-z0-9-]{1,40}$/u.test(row.id)||ids.has(row.id)||
         !galleryThemes.includes(row.theme)||!date(row.start)||!date(row.end)||
         row.start&&row.start>day||row.end&&row.end<day||
         row.dateFrom!==undefined&&!year(row.dateFrom)||row.dateTo!==undefined&&!year(row.dateTo)||
         row.dateFrom!==undefined&&row.dateTo!==undefined&&row.dateFrom>row.dateTo)return [];
      const providers=row.providers===undefined?undefined:
        Array.isArray(row.providers)?row.providers.filter((p:unknown)=>typeof p==='string'&&(galleryProviderIds as readonly string[]).includes(p)):[];
      if(providers&&!providers.length)return [];
      ids.add(row.id);
      return [{id:row.id,title,theme:row.theme,providers,start:row.start,end:row.end,query:{
        search:galleryText(row.search,110)||undefined,author:galleryText(row.author,80)||undefined,dateFrom:row.dateFrom,dateTo:row.dateTo,
      }}];
    });
  }catch{return [];}
}

function withinExhibition(art:GalleryCandidate,query:Exhibition['query']):boolean{
  const author=query.author?.normalize('NFKC').toLowerCase();
  const creator=(art.creator??art.creatorJa??'').normalize('NFKC').toLowerCase();
  return (!author||creator.includes(author))&&
    (query.dateFrom===undefined||(art.creationDateEnd??art.creationDateStart??-Infinity)>=query.dateFrom)&&
    (query.dateTo===undefined||(art.creationDateStart??art.creationDateEnd??Infinity)<=query.dateTo);
}

async function fromProvider(db:D1Database,provider:GalleryProvider,query:GalleryQuery,now:Date,fetcher:typeof fetch){
  const time=Math.floor(now.getTime()/1000);
  const status=await db.prepare('SELECT retry_at,failures FROM gallery_provider_status WHERE provider=?1')
    .bind(provider.id).first<ProviderStats>();
  if(status&&status.retry_at>time)return {ok:false,works:[] as GalleryCandidate[]};
  let works:GalleryCandidate[]=[];
  let rejected=0,failures=0,retryAt=0;
  try{
    const candidates=await provider.search(query,fetcher);
    works=candidates.flatMap(raw=>{
      const item=normalizeArtwork(raw,provider);
      if(item)return [item];
      rejected++;
      return [];
    });
  }catch(error){
    failures=Math.min(7,(status?.failures??0)+1);
    const backoff=Math.min(7200,120*2**(failures-1));
    retryAt=time+Math.max(backoff,error instanceof SourceError?error.retryAfter:0);
  }
  await db.prepare(
    'INSERT INTO gallery_provider_status(provider,retry_at,failures,attempts,successes,eligible,rejected) VALUES(?1,?2,?3,1,?4,?5,?6) ON CONFLICT(provider) DO UPDATE SET retry_at=excluded.retry_at,failures=excluded.failures,attempts=attempts+1,successes=successes+excluded.successes,eligible=eligible+excluded.eligible,rejected=rejected+excluded.rejected',
  ).bind(provider.id,retryAt,failures,Number(!failures),works.length,rejected).run();
  return {ok:!failures,works};
}

async function buildCatalog(db:D1Database,bucket:R2Bucket,providers:GalleryProvider[],selection:GalleryRequest,
                            show:Exhibition|undefined,displayExhibitions:GalleryCatalog['exhibitions'],now:Date,fetcher:typeof fetch,softwareJpeg:boolean,canonicalDedupe=false){
  const day=now.toISOString().slice(0,10);
  const budget=await db.prepare(
    'INSERT INTO gallery_refresh_budget(day,refreshes) VALUES(?1,1) ON CONFLICT(day) DO UPDATE SET refreshes=refreshes+1 WHERE refreshes<?2',
  ).bind(day,maxRefreshesPerDay).run();
  if(!budget.meta.changes)throw new SourceError(429,1800);
  const hour=Math.floor(now.getTime()/3600000);
  const mixed=selection.theme==='mixed'&&!show;
  const artProviders=providers.filter(provider=>artCollections.has(provider.id));
  const artCount=Math.min(artProviders.length,providers.length>=6?3:2);
  const dedicatedArt=new Set(Array.from({length:artCount},
    (_,index)=>artProviders[(hour+index)%artProviders.length]!.id));
  const deadline=AbortSignal.timeout(14_000);
  const discoveryDeadline=AbortSignal.timeout(7500);
  let outbound=0;
  const providerFetch:typeof fetch=(input,init)=>{
    if(outbound>=maxOutboundRequests)throw new Error('Gallery request limit');
    outbound++;
    return fetcher(input,{...init,signal:init?.signal?AbortSignal.any([init.signal,deadline]):deadline});
  };
  const reports=await Promise.allSettled(providers.map((provider,index)=>{
    const providerBudget=discoveryBudgets[provider.id]??1;
    const providerLimit=providerBudget>=6?Math.max(providerBudget,Math.floor(maxDiscoveryRequests/providers.length)):providerBudget;
    let providerRequests=0;
    const discover:typeof fetch=(input,init)=>{
      if(outbound>=maxDiscoveryRequests||providerRequests>=providerLimit)throw new Error('Gallery discovery request limit');
      providerRequests++;
      const signal=init?.signal?AbortSignal.any([init.signal,discoveryDeadline]):discoveryDeadline;
      return providerFetch(input,{...init,signal});
    };
    const mixedTheme=dedicatedArt.has(provider.id)?'fine-art':galleryThemes[(hour+index)%galleryThemes.length]!;
    const theme=show?.theme??(selection.theme==='mixed'?mixedTheme:selection.theme);
    return fromProvider(db,provider,{theme,page:gallerySearchPage(hour,provider.id),limit:8,...show?.query},now,discover);
  }));
  const candidates=reports.flatMap(report=>report.status==='fulfilled'?report.value.works:[])
    .filter(work=>!show||withinExhibition(work,show.query));
  const minimumFineArt=mixed?2:0;
  const distinct=canonicalDedupe?await dedupeApprovedAliases(db,candidates):candidates;
  const ordered=selectArtwork(distinct,String(hour),maxCatalogItems+4,minimumFineArt);
  const fresh=new Map<string,{candidate:GalleryCandidate;work:GalleryArtwork}>();
  const imageIds=new Set<string>();
  let imageAttempts=0;
  for(let start=0;start<ordered.length&&!deadline.aborted;start+=4){
    const images=await Promise.allSettled(ordered.slice(start,start+4).map(async candidate=>{
      imageAttempts++;
      const provider=providers.find(p=>p.id===candidate.provider)!;
      const image=await cacheArtworkImage(db,bucket,provider,candidate,now,providerFetch,{softwareJpeg});
      if(!image)return null;
      const id=await sha256Hex(new TextEncoder().encode(workKey(candidate)));
      return {candidate,work:{...candidate,id,image,fetchedAt:isoSeconds(now)}};
    }));
    for(const image of images){
      if(image.status!=='fulfilled'||!image.value)continue;
      const {work}=image.value;
      if(imageIds.has(work.image.id))continue;
      imageIds.add(work.image.id);
      fresh.set(work.id,image.value);
    }
  }
  const usable=Array.from(fresh.values(),({work})=>work);
  if(mixed&&usable.length<maxCatalogItems){
    const providerIds=new Set(providers.map(provider=>provider.id));
    const recent=await db.prepare(`WITH recent AS (
        SELECT asset_id,json FROM gallery_artworks ORDER BY rowid DESC LIMIT 64
      ) SELECT recent.json FROM recent JOIN gallery_assets AS a ON a.id=recent.asset_id
        WHERE a.expires_at>?1 AND json_valid(recent.json)`)
      .bind(Math.floor(now.getTime()/1000)).all<{json:string}>();
    for(const row of recent.results){
      const work=JSON.parse(row.json) as GalleryArtwork;
      if(!work?.image?.id||!providerIds.has(work.provider)||imageIds.has(work.image.id))continue;
      imageIds.add(work.image.id);
      usable.push(work);
    }
  }
  const unique=canonicalDedupe?await dedupeApprovedAliases(db,usable):usable;
  const artworks=selectArtwork(unique,String(hour),maxCatalogItems,minimumFineArt);
  let cachedWorks=0;
  const selectedByProvider:Record<string,number>={};
  for(const work of artworks){
    const item=fresh.get(work.id);
    if(item)await saveGalleryWork(db,work,item.candidate,now);
    else cachedWorks++;
    selectedByProvider[work.provider]=(selectedByProvider[work.provider]??0)+1;
  }
  console.info(JSON.stringify({event:'gallery_catalog',providerCount:providers.length,outbound,
    candidates:candidates.length,duplicates:candidates.length-new Set(candidates.map(workKey)).size,
    imageAttempts,available:artworks.length,cachedWorks,selectedByProvider}));
  if(!artworks.length)return null;
  const partial=cachedWorks>0||reports.some(report=>report.status==='rejected'||!report.value.ok)||artworks.length<maxCatalogItems;
  return makeEnvelope<GalleryCatalog>(gallerySource,isoSeconds(now),now,artworks.length<maxCatalogItems?900:catalogLifetime,
    {artworks:artworks.map(caption),exhibitions:displayExhibitions},partial?'partial':'ok');
}

async function roundForDevice(db:D1Database,catalog:GalleryArtwork[],providers:GalleryProvider[],
                              selection:GalleryRequest,now:Date,canonicalDedupe=false):Promise<GalleryArtwork[]>{
  const recent=new Set(selection.skip);
  const allowed=new Set(providers.map(p=>p.id));
  const images=new Set<string>(),pool:GalleryArtwork[]=[];
  function include(work:GalleryArtwork){
    if(!work?.image?.id||!allowed.has(work.provider)||images.has(work.image.id)||
       typeof work.id!=='string'||!/^[0-9a-f]{64}$/u.test(work.id)||typeof work.title!=='string'||
       !galleryThemes.includes(work.category)||!galleryUrl(work.sourceUrl))return;
    if(!selection.exhibition&&selection.theme!=='mixed'&&work.category!==selection.theme)return;
    images.add(work.image.id);
    pool.push(work);
  }
  catalog.forEach(include);
  // An exhibition may have upstream search constraints not present in a
  // saved record. Never expand its membership from the general collection.
  if(!selection.exhibition){
    const saved=await db.prepare(`SELECT w.json FROM gallery_artworks w
      JOIN gallery_assets a ON a.id=w.asset_id WHERE a.expires_at>?1
      ORDER BY w.rowid DESC LIMIT 192`).bind(Math.floor(now.getTime()/1000)).all<{json:string}>();
    for(const row of saved.results){
      try{include(JSON.parse(row.json) as GalleryArtwork);}catch{/* Ignore an invalid cache entry. */}
    }
  }
  const unique=canonicalDedupe?await dedupeApprovedAliases(db,pool):pool;
  const unseen=unique.filter(w=>!recent.has(w.id.slice(0,4)));
  // Prefix collisions only affect priority. On a small collection return the
  // least recent eligible work rather than leaving an empty display.
  const seed=String(Math.floor(now.getTime()/60_000));
  if(!unseen.length)return unique.sort((a,b)=>
    selection.skip!.indexOf(b.id.slice(0,4))-selection.skip!.indexOf(a.id.slice(0,4))).slice(0,maxCatalogItems);
  return selectArtwork(unseen,seed,maxCatalogItems,selection.theme==='mixed'?2:0);
}

// Save source text once on the individual D1 work. Keep the shared catalog,
// legacy clients and the per-artwork fields of a detail response compact.
function caption(work:GalleryArtwork):GalleryArtwork {
  return {...work,description:galleryDescription(work.description,180),
    descriptionJa:galleryDescription(work.descriptionJa,150)};
}

export async function readGallery(env:GalleryEnv,selection:GalleryRequest,now:Date,fetcher:typeof fetch,
                                  defer?:(task:Promise<unknown>)=>void){
  const startedAt=Date.now();
  const db=env.DB,bucket=env.GALLERY_IMAGES;
  if(!db||!bucket||env.PIXOVUE_GALLERY_ENABLED!=='true')return unavailable<GalleryCatalog>(gallerySource,now);
  const softwareJpeg=env.PIXOVUE_GALLERY_SOFTWARE_JPEG==='true';
  const shows=exhibitions(env.PIXOVUE_GALLERY_EXHIBITIONS,now);
  const configuredCollision=shows.some(show=>show.id===masterpiecesExhibition.id);
  const canonicalDedupe=env.PIXOVUE_GALLERY_MASTERPIECES_ENABLED==='true';
  const masterpiecesEnabled=canonicalDedupe&&selection.masterpieces===true;
  const wikimediaEnabled=env.PIXOVUE_GALLERY_WIKIMEDIA_ENABLED==='true';
  const displayExhibitions=shows.map(({id,title})=>({id,title}));
  if(masterpiecesEnabled&&!configuredCollision)displayExhibitions.push(masterpiecesExhibition);
  if(masterpiecesEnabled&&configuredCollision)console.warn('gallery_masterpieces_reserved_exhibition_collision');
  const currentTime=()=>new Date(now.getTime()+Date.now()-startedAt);
  const localize=async(works:GalleryArtwork[],long=false)=>{
    if(!env.GALLERY_AI||(!selection.translate&&!selection.ai))return works;
    const translated=[...works];
    const task=Promise.all(works.map(async(art,index)=>{
      const localized=await localizeArtwork(db,env,art,now,selection.translate,selection.ai,false,long).catch(()=>art);
      if(long&&!localized.descriptionAi){
        // Reuse an already paid-for caption if the expanded explanation failed.
        const cached=await localizeArtwork(db,env,caption(art),now,selection.translate,selection.ai,true).catch(()=>art);
        translated[index]={...localized,titleJa:localized.titleJa??cached.titleJa,creatorJa:localized.creatorJa??cached.creatorJa,
          descriptionJa:localized.descriptionJa??cached.descriptionJa,descriptionAi:!localized.descriptionJa&&cached.descriptionAi};
      }else translated[index]=localized;
    }));
    if(defer)defer(task);
    const waitMs=Math.max(0,Math.min(long?16000:5000,17000-(Date.now()-startedAt)));
    if(!waitMs)return works;
    let timeout:ReturnType<typeof setTimeout>|undefined;
    try{
      await Promise.race([task,new Promise<void>(resolve=>{timeout=setTimeout(resolve,waitMs);})]);
    }finally{if(timeout)clearTimeout(timeout);}
    return [...translated];
  };
  if(selection.artwork){
    if(masterpiecesEnabled){
      const masterwork=await getMasterpieceWork(db,selection.artwork,now);
      if(masterwork){
        if(!masterpieceProviderAllowed(masterwork.artwork,selection,wikimediaEnabled))return unavailable<GalleryCatalog>(gallerySource,now);
        const work=caption(masterwork.artwork);
        const localized=(await localize([work],Boolean(selection.longDescription&&selection.ai)))[0]??work;
        const checked=await getMasterpieceWork(db,selection.artwork,currentTime());
        if(!checked||checked.artwork.image.id!==work.image.id||
           !masterpieceProviderAllowed(checked.artwork,selection,wikimediaEnabled))return unavailable<GalleryCatalog>(gallerySource,now);
        const ttl=Math.min(catalogLifetime,checked.validUntil-Math.ceil(now.getTime()/1000));
        if(ttl<=0)return unavailable<GalleryCatalog>(gallerySource,now);
        const descriptionLong=selection.longDescription&&(localized.descriptionJa??localized.description);
        return makeEnvelope<GalleryCatalog>(gallerySource,isoSeconds(now),now,ttl,{
          artworks:[selection.detail?galleryDetailArtwork(caption(localized)):caption(localized)],exhibitions:displayExhibitions,
          ...(descriptionLong?{descriptionLong,descriptionLongAi:Boolean(localized.descriptionAi)}:{}),
        });
      }
    }
    const found=await db.prepare('SELECT w.json FROM gallery_artworks w JOIN gallery_assets a ON a.id=w.asset_id WHERE w.id=?1 AND a.expires_at>?2')
      .bind(selection.artwork,Math.floor(now.getTime()/1000)).first<{json:string}>();
    const work=found?JSON.parse(found.json) as GalleryArtwork:
      await restoreGalleryWork(db,bucket,selection.artwork,galleryProviders(env),now,fetcher,softwareJpeg);
    if(!work)return unavailable<GalleryCatalog>(gallerySource,now);
    const detail=selection.detail&&selection.longDescription;
    const original=caption(work);
    // Exact-length old rows may already have lost their last sentence.
    const source=detail?{...work,
      description:Array.from(work.description??'').length===180?original.description:galleryDescription(work.description,500),
      descriptionJa:Array.from(work.descriptionJa??'').length===150?original.descriptionJa:galleryDescription(work.descriptionJa,500),
    }:original;
    const long=Boolean(detail&&selection.ai&&!source.descriptionJa);
    const localized=(await localize([source],long))[0]??source;
    const artwork=caption(localized);
    const descriptionLong=detail&&(localized.descriptionJa??localized.description);
    return makeEnvelope<GalleryCatalog>(gallerySource,isoSeconds(now),now,catalogLifetime,
      {artworks:[selection.detail?galleryDetailArtwork(artwork):artwork],exhibitions:displayExhibitions,
        ...(descriptionLong?{descriptionLong,descriptionLongAi:Boolean(localized.descriptionAi)}:{})});
  }
  if(selection.exhibition===masterpiecesExhibition.id&&!configuredCollision){
    if(!masterpiecesEnabled||selection.theme!=='fine-art')return unavailable<GalleryCatalog>(gallerySource,now);
    const rows=await listMasterpieceWorks(db,now);
    const batch=selectMasterpieces(rows,selection,wikimediaEnabled,now);
    const localized=await localize(batch.map(row=>caption(row.artwork)));
    const checked=batch.length?await listMasterpieceWorks(db,currentTime()):[];
    const valid=new Map(checked.filter(row=>masterpieceProviderAllowed(row.artwork,selection,wikimediaEnabled))
      .map(row=>[row.artwork.id+'/'+row.artwork.image.id,row]));
    let ttl=300;
    const artworks=localized.filter(artwork=>{
      const current=valid.get(artwork.id+'/'+artwork.image.id);
      if(!current)return false;
      ttl=Math.min(ttl,current.validUntil-Math.ceil(now.getTime()/1000));
      return true;
    }).map(caption);
    return ttl>0?makeEnvelope<GalleryCatalog>(gallerySource,isoSeconds(now),now,ttl,
      {artworks,exhibitions:displayExhibitions},artworks.length===maxCatalogItems?'ok':'partial'):
      unavailable<GalleryCatalog>(gallerySource,now);
  }
  if(selection.wikimedia)return unavailable<GalleryCatalog>(gallerySource,now);
  const show=shows.find(x=>x.id===selection.exhibition);
  if(selection.exhibition&&!show)return unavailable<GalleryCatalog>(gallerySource,now);
  const providers=galleryProviders(env).filter(p=>(!selection.providers.length||selection.providers.includes(p.id))&&(!show?.providers||show.providers.includes(p.id)));
  if(!providers.length)return unavailable<GalleryCatalog>(gallerySource,now);
  const scopeVersion=(canonicalDedupe?'canon/':'')+(selection.theme==='mixed'||selection.theme==='fine-art'?'v2/':'');
  const scope=scopeVersion+[selection.theme,providers.map(p=>p.id).sort().join(','),show?JSON.stringify(show):''].join('/');
  const scopeHash=await sha256Hex(new TextEncoder().encode(scope));
  const result=await readScopedScene(db,gallerySource,scopeHash,gallerySource,now,
    ()=>buildCatalog(db,bucket,providers,selection,show,displayExhibitions,now,fetcher,softwareJpeg,canonicalDedupe),
    {maxStaleSeconds:48*3600,minimumNewScopeIntervalSeconds:10,scopeFamily:gallerySource});
  const catalog=result.payload as GalleryCatalog|null;
  // Discovery and retained assets have independent lifetimes. A backoff or
  // exhausted discovery budget must not strand a device on its previous batch.
  const available=catalog?.artworks??[];
  const works=selection.skip?await roundForDevice(db,available,providers,selection,now,canonicalDedupe):available;
  const artworks=await localize(works.map(caption));
  if(!catalog)return artworks.length||displayExhibitions.length?
    makeEnvelope<GalleryCatalog>(gallerySource,isoSeconds(now),now,60,{artworks,exhibitions:displayExhibitions},'partial'):result;
  return {...result,payload:{artworks,exhibitions:displayExhibitions}};
}
