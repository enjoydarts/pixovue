import assert from 'node:assert/strict';
import test from 'node:test';
import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { galleryProviderIds, type GalleryArtwork } from '../src/gallery/model.ts';
import { selectMasterpieces, type RankedMasterpiece } from '../src/gallery/masterpieces-catalog.ts';
import { gallerySelection, readGallery, type GalleryCatalog } from '../src/gallery/service.ts';

const now=new Date('2026-12-28T13:00:00Z');

test('negotiates the new collection only via v2 and requires an explicit, unrestricted Wikimedia opt-in',()=>{
  const valid='theme=fine-art&exhibition=masterpieces&caps=masterpieces-v1&wikimedia=1&providers='+galleryProviderIds.join(',');
  const selection=gallerySelection(new URLSearchParams(valid),true);
  assert.equal(selection?.masterpieces,true);
  assert.equal(selection?.wikimedia,true);
  assert.equal(gallerySelection(new URLSearchParams(valid),false),null);
  assert.equal(gallerySelection(new URLSearchParams('theme=fine-art&caps=masterpieces-v1&wikimedia=1&providers='+galleryProviderIds.join(',')),true),null);
  assert.equal(gallerySelection(new URLSearchParams('theme=fine-art&exhibition=masterpieces&caps=masterpieces-v1&wikimedia=1&providers=met'),true),null);
  assert.equal(gallerySelection(new URLSearchParams('caps=masterpieces-v2'),true),null);
});

test('a disabled collection stays unavailable and an empty enabled collection performs no upstream discovery',async()=>{
  const fetcher=async()=>{throw new Error('unexpected upstream call');};
  const select=gallerySelection(new URLSearchParams('theme=fine-art&exhibition=masterpieces&caps=masterpieces-v1'),true)!;
  const bucket={} as R2Bucket;
  const db={prepare(){throw new Error('unexpected database access');}} as unknown as D1Database;
  const disabled=await readGallery({DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true'},select,now,fetcher);
  assert.equal(disabled.status,'unavailable');
  const empty={prepare(query:string){
    assert.match(query,/gallery_masterwork_images/);
    return {bind:()=>({all:async()=>({results:[]})})};
  }} as unknown as D1Database;
  const enabled=await readGallery({DB:empty,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true',
    PIXOVUE_GALLERY_MASTERPIECES_ENABLED:'true'},select,now,fetcher);
  assert.equal(enabled.status,'partial');
  const catalog=enabled.payload as GalleryCatalog|null;
  assert.deepEqual(catalog?.artworks,[]);
  assert.equal(catalog?.exhibitions[0]?.id,'masterpieces');
  const old=gallerySelection(new URLSearchParams('theme=fine-art&exhibition=masterpieces'),true)!;
  assert.equal((await readGallery({DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true',
    PIXOVUE_GALLERY_MASTERPIECES_ENABLED:'true'},old,now,fetcher)).status,'unavailable');
});

function row(canonicalId:string,id:string,provider:string,imageId:string,score=1):RankedMasterpiece {
  const artwork={id,provider,providerId:id,title:id,creator:id,category:'fine-art',
    sourceUrl:'https://example.com/work',fetchedAt:now.toISOString(),image:{id:imageId,width:500,height:500}} satisfies GalleryArtwork;
  return {canonicalId,artwork,validUntil:Math.floor(now.getTime()/1000)+300,score};
}

test('prefers the museum variant, removes duplicate works and hashes, and respects the provider mask',()=>{
  const pieces=[row('wikidata:Q1','aaaa','wikimedia','x'),row('wikidata:Q1','bbbb','met','y'),
    row('wikidata:Q2','cccc','aic','v'),row('wikidata:Q3','dddd','wikimedia','z'),row('wikidata:Q4','eeee','cleveland','z')];
  const selection=gallerySelection(new URLSearchParams('theme=fine-art&exhibition=masterpieces&caps=masterpieces-v1&wikimedia=1&providers='+galleryProviderIds.join(',')),true)!;
  const result=selectMasterpieces(pieces,selection,true,now);
  assert.equal(new Set(result.map(work=>work.canonicalId)).size,result.length);
  assert.equal(new Set(result.map(work=>work.artwork.image.id)).size,result.length);
  assert.ok(!result.some(work=>work.artwork.id==='aaaa'));
  assert.deepEqual(selectMasterpieces(pieces,{...selection,providers:['met'],wikimedia:false},true,now).map(row=>row.artwork.id),['bbbb']);
  assert.ok(selectMasterpieces(pieces,selection,false,now).every(work=>work.artwork.provider!=='wikimedia'));
});
