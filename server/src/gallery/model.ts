export const galleryThemes = ['fine-art','time-travel','historical-atlas','natural-history','vintage-design','japanese-heritage'] as const;
export type GalleryTheme = typeof galleryThemes[number];
export type GallerySelection = GalleryTheme | 'mixed';
export const galleryProviderIds = ['europeana','aic','met','cleveland','smithsonian','japan-search','ndl','rijksmuseum'] as const;
export type GalleryQuery = {theme:GalleryTheme; page:number; limit:number; author?:string; dateFrom?:number; dateTo?:number; search?:string};
export type GalleryRights = {identifier?:string; url?:string; attribution?:string};
export type GalleryCandidate = {
  provider:string; providerId:string; title:string; titleJa?:string;
  creator?:string; creatorJa?:string; creationDate?:string; creationDateStart?:number; creationDateEnd?:number;
  description?:string; descriptionJa?:string; institution?:string; country?:string; category:GalleryTheme;
  tags?:string[]; image:{url:string}; rights?:GalleryRights; metadataRights?:string; sourceUrl:string;
};
export type GalleryProvider = {
  id:string; imageHosts:readonly string[];
  search(query:GalleryQuery,fetcher:typeof fetch):Promise<GalleryCandidate[]>;
};
export type GallerySourceQr = {size:number;bits:string};
export type GalleryArtwork = Omit<GalleryCandidate,'image'> & {
  id:string; fetchedAt:string; descriptionAi?:boolean;
  image:{id:string;width:number;height:number}; qr?:GallerySourceQr;
};

// Coprime to the 6-theme and 4-collection cycles. Search pages keep moving
// across hours, days and restarts, including single-provider and fixed themes.
// Rijksmuseum uses a position within its short Linked Art page traversal.
export function gallerySearchPage(hour:number,providerId:string):number {
  const window=providerId==='ndl'?7:providerId==='japan-search'?47:providerId==='rijksmuseum'?23:97;
  return 1+Math.max(0,Math.floor(hour))%window;
}

export function galleryText(value:unknown,max:number):string {
  if(typeof value!=='string')return '';
  return Array.from(value.replace(/<[^>]*>/gu,' ').replace(/[\p{Cc}\p{Cf}]/gu,' ').replace(/\s+/gu,' ').trim()).slice(0,max).join('');
}
// Short captions also pass through 513-byte C buffers. An old cached
// excerpt may end at exactly the former character limit without punctuation.
export function galleryDescription(value:unknown,limit:150|180|500):string|undefined {
  const text=galleryText(value,limit+1);
  if(!text)return undefined;
  const encoder=new TextEncoder(),bytes=limit===500?2000:512;
  const length=Array.from(text).length;
  const sentenceEnd=/(?:[。！？!?]|\.)(?:[」』）”’"]*)$|（抜粋）$/u;
  if((length<limit||length===limit&&sentenceEnd.test(text))&&encoder.encode(text).length<=bytes)return text;
  const suffix='（抜粋）';
  let excerpt:string|undefined;
  for(const match of text.matchAll(/(?:[。！？!?]|\.(?=[\s」』）”’"]|$))[」』）”’"]*/gu)){
    const part=text.slice(0,match.index+match[0].length)+suffix;
    if(Array.from(part).length>limit||encoder.encode(part).length>bytes)break;
    excerpt=part;
  }
  return excerpt;
}

export function galleryUrl(value:unknown,hosts?:readonly string[]):URL|null {
  if(typeof value!=='string'||value.length>1024||!/^https:\/\//iu.test(value)||/[\\\s\p{Cc}\p{Cf}]/u.test(value))return null;
  try {
    const url=new URL(value);
    if(url.protocol!=='https:'||url.username||url.password||url.port||url.hash||
       !/^[a-z0-9.-]+$/u.test(url.hostname)||!url.hostname.includes('.')||
       /^(?:\d+\.){3}\d+$/u.test(url.hostname)||/(?:^|\.)(?:localhost|local|internal|onion)$/u.test(url.hostname)||
       (hosts&&!hosts.includes(url.hostname)))return null;
    return url;
  }catch{return null;}
}

export function openRights(value:GalleryRights|undefined):GalleryRights|undefined {
  if(!value)return undefined;
  const identifier=galleryText(value.identifier,80)||undefined;
  const attribution=galleryText(value.attribution,120)||undefined;
  if(!value.url)return identifier||attribution?{identifier,attribution}:undefined;
  const url=galleryUrl(value.url.replace(/^http:\/\/creativecommons\.org\/publicdomain\//u,'https://creativecommons.org/publicdomain/'));
  if(!url)return identifier||attribution?{identifier,attribution}:undefined;
  if(!identifier)return {url:url.href,attribution};
  if(!['CC0','PDM','PD'].includes(identifier))return {identifier,url:url.href,attribution};
  const expected='https://creativecommons.org/publicdomain/'+(identifier==='CC0'?'zero':'mark')+'/1.0';
  const policies=['https://www.artic.edu/open-access/open-access-images','https://www.metmuseum.org/about-the-met/policies-and-documents/open-access','https://www.clevelandart.org/open-access','https://www.si.edu/openaccess'];
  if(url.search||(![expected,expected+'/'].includes(url.href)&&!(identifier!=='PDM'&&policies.includes(url.href))))return undefined;
  return {identifier,url:url.href,attribution};
}
const unsuitable=/\b(?:explicit sexual|pornography|pornographic|graphic violence|human remains|gore|sexually explicit|erotic|erotica|nude|nudity)\b|裸体|猥褻|性的描写|人体遺骸/iu;
const safeYear=(n:number|undefined)=>typeof n==='number'&&Number.isInteger(n)&&n>=-10000&&n<=2100?n:undefined;

export function normalizeArtwork(raw:GalleryCandidate,provider:GalleryProvider):GalleryCandidate|null {
  const title=galleryText(raw.title,116),titleJa=galleryText(raw.titleJa,116);
  const description=galleryText(raw.description,501),descriptionJa=galleryText(raw.descriptionJa,501);
  const metadataRights=galleryText(raw.metadataRights,110)||undefined;
  const tags=(Array.isArray(raw.tags)?raw.tags:[]).slice(0,8).map(t=>galleryText(t,35)).filter(Boolean);
  const rights=openRights(raw.rights),image=galleryUrl(raw.image?.url,provider.imageHosts),source=galleryUrl(raw.sourceUrl);
  if(!title||raw.provider!==provider.id||typeof raw.providerId!=='string'||
     !/^[A-Za-z0-9._/:\-]{1,160}$/u.test(raw.providerId)||!galleryThemes.includes(raw.category)||
     !image||!source||unsuitable.test([title,titleJa,description,descriptionJa,...tags].join(' ')))return null;
  return {
    provider:provider.id,providerId:raw.providerId,title,titleJa:titleJa||undefined,
    creator:galleryText(raw.creator,90)||undefined,creatorJa:galleryText(raw.creatorJa,90)||undefined,
    description:galleryDescription(description,500),descriptionJa:galleryDescription(descriptionJa,500),
    creationDate:galleryText(raw.creationDate,48)||undefined,
    creationDateStart:safeYear(raw.creationDateStart),creationDateEnd:safeYear(raw.creationDateEnd),
    institution:galleryText(raw.institution,96)||undefined,country:galleryText(raw.country,60)||undefined,
    category:raw.category,tags,image:{url:image.href},rights,metadataRights,sourceUrl:source.href,
  };
}
const identity=(s:string)=>s.normalize('NFKC').toLowerCase().replace(/[^\p{L}\p{N}]/gu,'');
type ArtworkIdentity=Pick<GalleryCandidate,'provider'|'providerId'|'title'|'creator'|'creatorJa'|'creationDateStart'|'creationDate'>;
type RankableArtwork=ArtworkIdentity&Pick<GalleryCandidate,'titleJa'|'institution'|'country'|'category'>;
export function workKey(work:ArtworkIdentity):string {
  const title=identity(work.title), creator=identity(work.creator??work.creatorJa??'');
  const year=work.creationDateStart??work.creationDate?.match(/\b\d{3,4}\b/u)?.[0];
  return title.length>=5&&creator.length>=3&&year!==undefined ? [title,creator,year].join('/') : work.provider+'/'+work.providerId;
}
const scatter=(text:string)=>{
  let hash=2166136261;
  for(const c of text)hash=Math.imul(hash^c.codePointAt(0)!,16777619);
  return hash>>>0;
};
export function selectArtwork<T extends RankableArtwork>(candidates:readonly T[],seed:string,count:number,minimumFineArt=0):T[] {
  const pool=candidates.map(work=>({
    work,key:workKey(work),tie:scatter(seed+'/'+work.provider+'/'+work.providerId),
    score:Number(Boolean(work.creator))+Number(Boolean(work.creationDate))+Number(Boolean(work.institution))+Number(Boolean(work.titleJa)),
  }));
  const artTarget=Math.min(count,minimumFineArt,
    new Set(pool.filter(item=>item.work.category==='fine-art').map(item=>item.key)).size);
  const seen=new Set<string>(),weights=new Map<string,number>(),out:T[]=[];
  let fineArtCount=0;
  const providerCount=(work:T)=>weights.get('p:'+work.provider)??0;
  const family=(w:T)=>identity((w.titleJa||w.title).replace(/(?:\s+|[ #_-])(?:[ivxlcdm]+|[0-9]+)$/iu,'')).slice(0,24);
  const features=(w:T)=>[
    'p:'+w.provider,'t:'+w.category,
    ...(w.creator?['a:'+identity(w.creator)]:[]),
    // A short normalized title family catches numbered parts and series
    // variants without making exact title identity the only dedupe key.
    's:'+family(w),
    ...(w.country?['c:'+identity(w.country)]:[]),...(w.creationDateStart!==undefined?['d:'+Math.floor(w.creationDateStart/50)]:[]),
  ];
  const score=(item:typeof pool[number])=>features(item.work).reduce((s,k)=>s-(weights.get(k)??0)*(k.startsWith('p:')?5:2),item.score);
  while(out.length<count&&pool.length){
    const artDue=fineArtCount<artTarget&&(out.length===0||count-out.length<=artTarget-fineArtCount);
    pool.sort((a,b)=>(artDue?Number(b.work.category==='fine-art')-Number(a.work.category==='fine-art'):0)
      ||providerCount(a.work)-providerCount(b.work)||score(b)-score(a)||a.tie-b.tie);
    const entry=pool.shift()!;
    if(seen.has(entry.key))continue;
    seen.add(entry.key);
    out.push(entry.work);
    if(entry.work.category==='fine-art')fineArtCount++;
    for(const key of features(entry.work))weights.set(key,(weights.get(key)??0)+1);
  }
  return out;
}
export async function sha256Hex(bytes:ArrayBuffer|Uint8Array<ArrayBuffer>):Promise<string> {
  const digest=await crypto.subtle.digest('SHA-256',bytes);
  return Array.from(new Uint8Array(digest),b=>b.toString(16).padStart(2,'0')).join('');
}
