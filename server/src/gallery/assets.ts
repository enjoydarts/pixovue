import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { galleryUrl, sha256Hex, type GalleryCandidate, type GalleryProvider } from './model.ts';

export const maxGalleryBytes=524288;
export const maxGalleryWidth=1280;
export const maxGalleryHeight=800;
const assetLifetime=14*86400;
const prefix='gallery/v1/';
const digestPattern=/^[0-9a-f]{64}$/u;
const assetKeyPattern=/^gallery\/v1\/[0-9a-f]{64}\/[a-f0-9-]{36}\.jpg$/u;
const jpegMimes=new Set(['image/jpeg']);

type ArtImage={id:string;width:number;height:number};
type StoredImage=ArtImage&{object_key:string;size:number;expires_at:number};

function jpegHeader(data:Uint8Array):{width:number;height:number;progressive:boolean}|null {
  if(data.length<16||data.length>maxGalleryBytes||data[0]!==0xff||data[1]!==0xd8||
     data[data.length-2]!==0xff||data[data.length-1]!==0xd9)return null;
  let size:{width:number;height:number;progressive:boolean}|null=null;
  let i=2;
  while(i+4<=data.length){
    if(data[i++]!==0xff)return null;
    while(data[i]===0xff)i++;
    const marker=data[i++]!;
    if(marker===0||marker===0xd8||marker===0xd9||marker===1||(marker>=0xd0&&marker<=0xd7))return null;
    const length=(data[i]!<<8)|data[i+1]!;
    if(length<2||i+length>data.length)return null;
    if(marker===0xda)return size&&length>=6&&i+length<data.length-2?size:null;
    if(marker>=0xc0&&marker<=0xcf&&marker!==0xc4&&marker!==0xc8&&marker!==0xcc){
      if((marker!==0xc0&&marker!==0xc2)||size||length!==17||data[i+2]!==8||data[i+7]!==3)return null;
      const height=(data[i+3]!<<8)|data[i+4]!,width=(data[i+5]!<<8)|data[i+6]!;
      if(width<64||height<64||width>1600||height>1600)return null;
      size={width,height,progressive:marker===0xc2};
    }
    i+=length;
  }
  return null;
}
export function galleryJpegSize(data:Uint8Array):{width:number;height:number}|null {
  const header=jpegHeader(data);
  return header&&!header.progressive&&header.width<=maxGalleryWidth&&header.height<=maxGalleryHeight?
    {width:header.width,height:header.height}:null;
}

async function resampleJpeg(bytes:Uint8Array,header:NonNullable<ReturnType<typeof jpegHeader>>){
  const {decode,encode}=await import('jpeg-js');
  const input=decode(bytes,{useTArray:true,formatAsRGBA:true,maxResolutionInMP:2.56,
    maxMemoryUsageInMB:32,tolerantDecoding:false});
  if(input.width!==header.width||input.height!==header.height)return null;
  const ratio=Math.min(1,maxGalleryWidth/input.width,maxGalleryHeight/input.height);
  const width=Math.floor(input.width*ratio),height=Math.floor(input.height*ratio);
  if(width<64||height<64)return null;
  const data=new Uint8Array(width*height*4);
  for(let y=0;y<height;y++){
    for(let x=0;x<width;x++){
      const from=(Math.floor(y/ratio)*input.width+Math.floor(x/ratio))*4;
      const to=(y*width+x)*4;
      data[to]=input.data[from]!;data[to+1]=input.data[from+1]!;data[to+2]=input.data[from+2]!;data[to+3]=255;
    }
  }
  const output=Uint8Array.from(encode({width,height,data},78).data);
  return galleryJpegSize(output)?{bytes:output,width,height}:null;
}

async function boundedImage(response:Response):Promise<Uint8Array<ArrayBuffer>|null>{
  const type=response.headers.get('Content-Type')?.split(';',1)[0]?.trim().toLowerCase()??'';
  const size=response.headers.get('Content-Length');
  if(!response.ok||!jpegMimes.has(type)||!response.body||
     (size!==null&&(!/^\d+$/u.test(size)||Number(size)<16||Number(size)>maxGalleryBytes))){
    await response.body?.cancel().catch(()=>{});
    return null;
  }
  const bytes=new Uint8Array(size!==null?Number(size):maxGalleryBytes);
  let used=0;
  const reader=response.body.getReader();
  try{
    for(;;){
      const {value,done}=await reader.read();
      if(done)break;
      if(value.length>bytes.length-used){
        await reader.cancel().catch(()=>{});
        return null;
      }
      bytes.set(value,used);used+=value.length;
    }
    if(size!==null&&used!==bytes.length)return null;
    return bytes.subarray(0,used);
  }finally{reader.releaseLock();}
}

export async function downloadGalleryImage(url:string,hosts:readonly string[],fetcher:typeof fetch,softwareJpeg=false){
  let address=galleryUrl(url,hosts);
  if(!address)return null;
  const signal=AbortSignal.timeout(5500);
  for(let redirects=0;redirects<=2;redirects++){
    const response=await fetcher(address.href,{
      headers:{Accept:'image/jpeg','User-Agent':'Pixovue-Gallery/1.0 (+https://github.com/enjoydarts/pixovue)'},
      redirect:'manual',signal,
    });
    if([301,302,303,307,308].includes(response.status)){
      const location=response.headers.get('Location');
      await response.body?.cancel().catch(()=>{});
      if(!location||redirects===2)return null;
      address=galleryUrl(new URL(location,address).href,hosts);
      if(!address)return null;
      continue;
    }
    const bytes=await boundedImage(response);
    const dimensions=bytes&&galleryJpegSize(bytes);
    if(!bytes)return null;
    if(dimensions)return {bytes,...dimensions};
    const header=softwareJpeg?jpegHeader(bytes):null;
    if(!header)return null;
    try{return await resampleJpeg(bytes,header);}catch{return null;}
  }
  return null;
}

export async function cacheArtworkImage(db:D1Database,bucket:R2Bucket,provider:GalleryProvider,
                                        artwork:GalleryCandidate,now:Date,fetcher:typeof fetch,
                                        options:{softwareJpeg?:boolean;expectedId?:string}={}):Promise<ArtImage|null>{
  const time=Math.floor(now.getTime()/1000);
  const source=await sha256Hex(new TextEncoder().encode([provider.id,artwork.image.url,artwork.rights?.url].join('\n')));
  const previous=await db.prepare(
    'SELECT a.id,a.object_key,a.width,a.height,a.size,a.expires_at FROM gallery_asset_sources s JOIN gallery_assets a ON a.id=s.asset_id WHERE s.source_key=?1 AND a.expires_at>?2',
  ).bind(source,time+86400).first<StoredImage>();
  if(previous&&(!options.expectedId||previous.id===options.expectedId)){
    const cached=await bucket.head(previous.object_key);
    if(cached?.size===previous.size&&cached.customMetadata?.hash===previous.id&&cached.httpMetadata?.contentType==='image/jpeg')
      return {id:previous.id,width:previous.width,height:previous.height};
  }
  const downloaded=await downloadGalleryImage(artwork.image.url,provider.imageHosts,fetcher,options.softwareJpeg);
  if(!downloaded)return null;
  const id=await sha256Hex(downloaded.bytes);
  if(options.expectedId&&id!==options.expectedId)return null;
  const expires=time+assetLifetime;
  const existing=await db.prepare('SELECT object_key,expires_at FROM gallery_assets WHERE id=?1').bind(id).first<Pick<StoredImage,'object_key'|'expires_at'>>();
  const current=existing&&existing.expires_at>time+86400?await bucket.head(existing.object_key):null;
  const reuse=current?.customMetadata?.hash===id&&current.size===downloaded.bytes.length&&current.httpMetadata?.contentType==='image/jpeg';
  const linkSource=db.prepare('INSERT INTO gallery_asset_sources(source_key,asset_id) VALUES(?1,?2) ON CONFLICT(source_key) DO UPDATE SET asset_id=excluded.asset_id')
    .bind(source,id);
  if(reuse){
    await linkSource.run();
    return {id,width:downloaded.width,height:downloaded.height};
  }
  const objectKey=prefix+id+'/'+crypto.randomUUID()+'.jpg';
  // A failed or interrupted publication leaves a cleanup record for this unique key.
  await db.prepare('INSERT INTO gallery_asset_deletions(object_key,due_at) VALUES(?1,?2)')
    .bind(objectKey,time+3600).run();
  await bucket.put(objectKey,downloaded.bytes,{
    httpMetadata:{contentType:'image/jpeg'},
    customMetadata:{hash:id,width:String(downloaded.width),height:String(downloaded.height)},
  });
  await db.batch([
    db.prepare('INSERT INTO gallery_assets(id,object_key,width,height,size,expires_at) VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(id) DO UPDATE SET object_key=excluded.object_key,expires_at=excluded.expires_at')
      .bind(id,objectKey,downloaded.width,downloaded.height,downloaded.bytes.length,expires),
    linkSource,
    db.prepare('DELETE FROM gallery_asset_deletions WHERE object_key=?1').bind(objectKey),
  ]);
  return {id,width:downloaded.width,height:downloaded.height};
}

export async function galleryImageResponse(request:Request,db:D1Database,bucket:R2Bucket,id:string,now:Date):Promise<Response|null>{
  if(!digestPattern.test(id))return null;
  const row=await db.prepare('SELECT id,object_key,width,height,size,expires_at FROM gallery_assets WHERE id=?1 AND expires_at>?2')
    .bind(id,Math.floor(now.getTime()/1000)).first<StoredImage>();
  if(!row||row.size<16||row.size>maxGalleryBytes||row.width<64||row.width>maxGalleryWidth||row.height<64||row.height>maxGalleryHeight)return null;
  const headers={
    'Cache-Control':'private, max-age=3600, no-transform','Vary':'Authorization','X-Content-Type-Options':'nosniff',
    'ETag':'"'+id+'"',
  };
  if(request.headers.get('If-None-Match')===headers.ETag)return new Response(null,{status:304,headers});
  const file=await bucket.get(row.object_key);
  if(!file||file.size!==row.size||file.httpMetadata?.contentType!=='image/jpeg'||file.customMetadata?.hash!==id)return null;
  return new Response(file.body as unknown as ReadableStream,{
    headers:{...headers,'Content-Type':'image/jpeg','Content-Length':String(file.size)},
  });
}

export async function pruneGalleryAssets(db:D1Database,bucket:R2Bucket,now:Date):Promise<void>{
  const time=Math.floor(now.getTime()/1000);
  await db.prepare(`DELETE FROM gallery_assets WHERE id IN
    (SELECT id FROM gallery_assets WHERE expires_at<?1 ORDER BY expires_at LIMIT 320)`)
    .bind(time-3600).run();
  const {results}=await db.prepare('SELECT object_key FROM gallery_asset_deletions WHERE due_at<=?1 ORDER BY due_at LIMIT 320')
    .bind(time).all<{object_key:string}>();
  const keys=results.map(row=>row.object_key);
  if(!keys.length)return;
  const galleryKeys=keys.filter(key=>assetKeyPattern.test(key));
  if(galleryKeys.length)await bucket.delete(galleryKeys);
  for(let start=0;start<keys.length;start+=80){
    const group=keys.slice(start,start+80);
    await db.prepare(`DELETE FROM gallery_asset_deletions WHERE object_key IN (${group.map(()=>'?').join(',')})`)
      .bind(...group).run();
  }
}
