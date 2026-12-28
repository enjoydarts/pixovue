import type { D1Database } from '@cloudflare/workers-types';
import type { GalleryArtwork } from './model.ts';
import type { GalleryRequest } from './service.ts';

export const masterpiecesExhibition = {id:'masterpieces', title:'Masterpieces / 世界の名画'} as const;
export const masterpiecesCapability = 'masterpieces-v1';

export type RankedMasterpiece = {
  artwork:GalleryArtwork;
  canonicalId:string;
  validUntil:number;
  score:number;
};

export function masterpieceProviderAllowed(artwork:GalleryArtwork, selection:GalleryRequest, wikimediaEnabled:boolean):boolean {
  if(artwork.provider==='wikimedia')return wikimediaEnabled&&selection.wikimedia===true;
  return selection.providers.length===0||selection.providers.includes(artwork.provider);
}

function dailyWeight(work:RankedMasterpiece, day:string):number {
  let hash=2166136261;
  for(const c of day+'/'+work.canonicalId)hash=Math.imul(hash^c.charCodeAt(0),16777619);
  const random=(1+(hash>>>0))/4294967297;
  return -Math.log(random)/(1+4*Math.max(0,Math.min(1,work.score)));
}

export function selectMasterpieces(rows:RankedMasterpiece[], selection:GalleryRequest,
                                  wikimediaEnabled:boolean, now:Date):RankedMasterpiece[] {
  const skip=new Set(selection.skip??[]);
  const eligible=rows.filter(row=>masterpieceProviderAllowed(row.artwork,selection,wikimediaEnabled));
  const older=new Set(eligible.filter(row=>skip.has(row.artwork.id.slice(0,4))).map(row=>row.canonicalId));
  const day=now.toISOString().slice(0,10)+'/'+(selection.skip??[]).join('/');
  const ranked=eligible.map(row=>({row,weight:dailyWeight(row,day)})).sort((a,b)=>
    Number(older.has(a.row.canonicalId))-Number(older.has(b.row.canonicalId))||
    a.weight-b.weight||
    Number(a.row.artwork.provider==='wikimedia')-Number(b.row.artwork.provider==='wikimedia')||
    a.row.artwork.id.localeCompare(b.row.artwork.id));
  const artworks:RankedMasterpiece[]=[];
  const canonical=new Set<string>(), images=new Set<string>(), artists=new Map<string,number>();
  for(const {row} of ranked) {
    if(canonical.has(row.canonicalId)||images.has(row.artwork.image.id))continue;
    const artist=(row.artwork.creator??row.artwork.creatorJa??'').normalize('NFKC').toLowerCase();
    if(artist&&(artists.get(artist)??0)>=2)continue;
    artworks.push(row);
    canonical.add(row.canonicalId);
    images.add(row.artwork.image.id);
    if(artist)artists.set(artist,(artists.get(artist)??0)+1);
    if(artworks.length===6)break;
  }
  return artworks;
}

export async function dedupeApprovedAliases<T extends {provider:string;providerId:string}>(
  db:D1Database, works:T[],
):Promise<T[]> {
  if(works.length<2)return works;
  const pairs=new Map<string,[string,string]>();
  for(const work of works)pairs.set(JSON.stringify([work.provider,work.providerId]),[work.provider,work.providerId]);
  const aliasKeys=new Map<string,string>();
  const values=[...pairs.values()];
  for(let offset=0;offset<values.length;offset+=40) {
    const batch=values.slice(offset,offset+40);
    const {results}=await db.prepare(
      'SELECT provider,provider_object_id,canonical_id FROM gallery_masterwork_aliases '+
      'WHERE reviewed_at IS NOT NULL AND (provider,provider_object_id) IN (VALUES '+batch.map(()=>'(?,?)').join(',')+')',
    ).bind(...batch.flat()).all<{provider:string;provider_object_id:string;canonical_id:string}>();
    for(const row of results)aliasKeys.set(JSON.stringify([row.provider,row.provider_object_id]),row.canonical_id);
  }
  const seen=new Set<string>();
  return works.filter(work=>{
    const alias=aliasKeys.get(JSON.stringify([work.provider,work.providerId]));
    if(!alias)return true;
    if(seen.has(alias))return false;
    seen.add(alias);
    return true;
  });
}
