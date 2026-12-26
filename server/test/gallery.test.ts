import assert from 'node:assert/strict';
import test from 'node:test';
import {readFileSync} from 'node:fs';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import type {D1Database,R2Bucket} from '@cloudflare/workers-types';
import {handle,hashToken} from '../src/index.ts';
import {cacheArtworkImage,downloadGalleryImage,galleryJpegSize,pruneGalleryAssets} from '../src/gallery/assets.ts';
import {galleryFixture,galleryFixtureImage} from '../src/gallery/fixture.ts';
import {decodeGalleryLocalization,localizeArtwork} from '../src/gallery/localize.ts';
import {galleryUrl,openRights,selectArtwork,sha256Hex,type GalleryCandidate} from '../src/gallery/model.ts';
import {gallerySourceQr} from '../src/gallery/qr.ts';
import {exhibitions,gallerySelection,readGallery} from '../src/gallery/service.ts';
import {pruneGalleryWorkSources,restoreGalleryWork,saveGalleryWork} from '../src/gallery/work-sources.ts';

const now=new Date('2026-12-25T00:00:00Z');
const fixture=galleryFixture(now);
async function sample(index=0){
  const artwork=fixture.payload!.artworks[index]!;
  return new Uint8Array(await galleryFixtureImage(artwork.image.id)!.arrayBuffer());
}
function storage(){
  const sqlite=new DatabaseSync(':memory:');
  for(const migration of ['0017_scene_scoped_cache.sql','0018_gallery.sql','0019_gallery_work_sources.sql'])
    sqlite.exec(readFileSync(new URL('../migrations/'+migration,import.meta.url),'utf8'));
  const db={
    prepare(sql:string){
      return {bind(...args:SQLInputValue[]){
        const statement=sqlite.prepare(sql);
        return {
          first:async()=>statement.get(...args)??null,
          all:async()=>({results:statement.all(...args)}),
          run:async()=>({meta:{changes:Number(statement.run(...args).changes)}}),
        };
      }};
    },
    batch:async(statements:Array<{run:()=>Promise<unknown>}>)=>Promise.all(statements.map(statement=>statement.run())),
  } as unknown as D1Database;
  const objects=new Map<string,{size:number;bytes:Uint8Array<ArrayBuffer>;httpMetadata?:{contentType:string};customMetadata?:Record<string,string>}>();
  const bucket={
    head:async(key:string)=>objects.get(key)??null,
    get:async(key:string)=>{const entry=objects.get(key);return entry?{...entry,body:new Response(entry.bytes).body}:null;},
    put:async(key:string,bytes:Uint8Array<ArrayBuffer>,options:{httpMetadata:{contentType:string};customMetadata:Record<string,string>})=>{
      objects.set(key,{...options,size:bytes.length,bytes});
    },
    delete:async(keys:string|string[])=>{for(const key of [keys].flat())objects.delete(key);},
  } as unknown as R2Bucket;
  return {db,sqlite,bucket,objects};
}
const candidate=(provider:string,providerId:string,title='Synthetic Landscape'):GalleryCandidate=>({
  provider,providerId,title,creator:'Synthetic Artist',creationDateStart:1890,
  category:'fine-art',image:{url:'https://example.org/image.jpg'},
  metadataRights:'CC0',rights:{identifier:'CC0',url:'https://creativecommons.org/publicdomain/zero/1.0/'},
  sourceUrl:'https://example.org/work',
});

test('drops conflicting rights labels and rejects nonpublic URLs, unsafe redirects and oversized JPEGs',async()=>{
  assert.equal(openRights({identifier:'PDM',url:'https://creativecommons.org/licenses/by/4.0/'}),undefined);
  assert.ok(openRights({identifier:'CC0',url:'http://creativecommons.org/publicdomain/zero/1.0/'}));
  for(const url of ['https://127.0.0.1/a','https://[::1]/','https://example.org@private.local/photo',
    'https://example.org.evil.com/', 'https://example.org:8443/x','http://example.org/x'])assert.equal(galleryUrl(url,['example.org']),null);
  let calls=0;
  const redirected:typeof fetch=async()=>{calls++;return new Response(null,{status:302,headers:{location:'https://127.0.0.1/image.jpg'}});};
  assert.equal(await downloadGalleryImage('https://example.org/a',['example.org'],redirected),null);
  assert.equal(calls,1);
  const bytes=await sample();
  assert.deepEqual(galleryJpegSize(bytes),{width:400,height:250});
  assert.equal(galleryJpegSize(bytes.subarray(0,bytes.length-2)),null);
  assert.equal(await downloadGalleryImage('https://example.org/a',['example.org'],async()=>
    new Response(bytes,{headers:{'content-type':'image/jpeg','content-length':'524289'}})),null);
});

test('deduplicates equivalent works across providers, balances providers, validates exhibits and AI output',()=>{
  const result=selectArtwork([
    candidate('aic','a'),candidate('met','b'),candidate('met','c','Roman aqueduct'),
    candidate('aic','d','Snow mountains'),
  ],'day',4);
  assert.equal(result.length,3);
  assert.notEqual(result[0]?.provider,result[1]?.provider);
  assert.equal(gallerySelection(new URLSearchParams('theme=mixed&theme=fine-art')),null);
  assert.equal(gallerySelection(new URLSearchParams('providers=unknown')),null);
  assert.equal(gallerySelection(new URLSearchParams('artwork=arbitrary-link')),null);
  assert.equal(gallerySelection(new URLSearchParams('detail=1')),null);
  assert.equal(gallerySelection(new URLSearchParams('artwork='+'a'.repeat(64)+'&detail=0')),null);
  assert.deepEqual(exhibitions(JSON.stringify([
    {id:'snow',title:'冬の風景',theme:'fine-art',start:'2026-12-24',end:'2027-01-12'},
    {id:'closed',title:'旧展示',theme:'fine-art',end:'2026-12-24'},
  ]),now).map(x=>x.id),['snow']);
  assert.deepEqual(decodeGalleryLocalization({response:'{"titleJa":"日本語","unexpected":"secret"}'}),{
    titleJa:'日本語',creatorJa:undefined,descriptionJa:undefined,
  });
  assert.deepEqual(decodeGalleryLocalization({choices:[{message:{content:'{"title":"青の研究","creator":"Synthetic Artist","institution":"Synthetic Museum"}'}}]}),{
    titleJa:'青の研究',creatorJa:undefined,descriptionJa:undefined,
  });
  assert.deepEqual(decodeGalleryLocalization({response:'{"titleJa":"作品名","creatorJa":null}'}),{
    titleJa:'作品名',creatorJa:undefined,descriptionJa:undefined,
  });
  const explanation='作品は明るい色彩を用いた風景画で、作者は自然の移ろいを丁寧な筆致で表現しています。展示館に所蔵され、十九世紀末に制作されたと考えられます。画面には穏やかな空と遠くまで続く丘が描かれ、細やかな色の重なりから当時の風景への関心が伝わります。';
  assert.equal(decodeGalleryLocalization({choices:[{finish_reason:'length',message:{content:JSON.stringify({descriptionJa:explanation})}}]}),null);
  assert.equal(decodeGalleryLocalization({choices:[{finish_reason:'stop',message:{content:JSON.stringify({descriptionJa:explanation})}}]})?.descriptionJa,explanation);
  assert.equal(decodeGalleryLocalization({response:JSON.stringify({descriptionJa:explanation+'続きかけて終わる'})})?.descriptionJa,explanation);
  const endedThenCut=decodeGalleryLocalization({response:JSON.stringify({descriptionJa:explanation+'途中の未完文'})})?.descriptionJa;
  assert.equal(endedThenCut,explanation);
  assert.equal(decodeGalleryLocalization({response:JSON.stringify({descriptionJa:explanation+'😀'+ 'あ'.repeat(20)+'。'})})?.descriptionJa,explanation+'😀'+ 'あ'.repeat(20)+'。');
  const longExplanation=explanation.repeat(3);
  const decodedLong=decodeGalleryLocalization({response:JSON.stringify({descriptionJa:longExplanation})},true)?.descriptionJa;
  assert.ok(decodedLong);
  assert.ok(Array.from(decodedLong!).length>=80&&Array.from(decodedLong!).length<=500);
  assert.ok(new TextEncoder().encode(decodedLong!).length<=2000);
  assert.ok(/[。！？.!?]$/u.test(decodedLong!));
  assert.equal(decodeGalleryLocalization({response:JSON.stringify({descriptionJa:explanation})},true)?.descriptionJa,explanation);
  const decimalSentence='作品の寸法は19.5センチで、制作時期は20世紀初頭とされています。'.repeat(3);
  assert.equal(decodeGalleryLocalization({response:JSON.stringify({descriptionJa:decimalSentence})})?.descriptionJa,decimalSentence);
});

test('selects fine art first and uses available provider diversity before repeating a source',()=>{
  const candidates=[
    candidate('met','painting-a','Landscape at Dusk'),
    candidate('met','painting-b','Portrait in Blue'),
    candidate('met','painting-c','Garden with a Bridge'),
    {...candidate('aic','history-a','Railway Station'),category:'time-travel' as const},
    {...candidate('cleveland','nature-a','Botanical Study'),category:'natural-history' as const},
    {...candidate('europeana','map-a','Chart of the Coast'),category:'historical-atlas' as const},
  ];
  const selected=selectArtwork(candidates,'provider-diversity',5,2);
  assert.equal(selected[0]?.category,'fine-art');
  assert.equal(selected.filter(work=>work.category==='fine-art').length,2);
  assert.deepEqual(new Set(selected.map(work=>work.provider)),new Set(['met','aic','cleveland','europeana']));
  assert.equal(selected.length,5);
});

test('does not force a fine-art quota when no eligible fine-art candidates exist',()=>{
  const candidates=[
    {...candidate('met','history-a','Old Station'),category:'time-travel' as const},
    {...candidate('aic','history-b','Historic Square'),category:'time-travel' as const},
  ];
  const selected=selectArtwork(candidates,'no-fine-art',5,2);
  assert.equal(selected.length,2);
  assert.ok(selected.every(work=>work.category==='time-travel'));
  assert.deepEqual(new Set(selected.map(work=>work.provider)),new Set(['met','aic']));
});

test('encodes only bounded public source links into a QR module stream',()=>{
  const url='https://github.com/enjoydarts/pixovue';
  const qr=gallerySourceQr(url);
  assert.ok(qr);
  assert.ok(qr.size>=21&&qr.size<=49&&(qr.size-21)%4===0);
  const packed=Uint8Array.from(atob(qr.bits),c=>c.charCodeAt(0));
  assert.equal(packed.length,Math.ceil(qr.size*qr.size/8));
  const dark=(row:number,column:number)=>{
    const bit=row*qr.size+column;
    return Boolean(packed[bit>>3]!&(0x80>>(bit%8)));
  };
  // Validate the orientation of the top-left finder with a continuous bit stream.
  assert.ok(dark(0,0)&&dark(0,6)&&dark(3,3));
  assert.ok(!dark(1,1)&&!dark(7,7));
  assert.equal(gallerySourceQr('http://example.org'),null);
  assert.equal(gallerySourceQr('https://example.org/?api_key=secret'),null);
  assert.equal(gallerySourceQr('https://example.org/'+'x'.repeat(200)),null);
});

test('uses Workers AI only within the monthly allowance and reuses the translated work',async()=>{
  const {db}=storage();
  let calls=0;
  const ai={run:async(model:string)=>{
    assert.equal(model,'@cf/zai-org/glm-4.7-flash');
    calls++;
    return {response:'{"titleJa":"日本語の作品名"}'};
  }};
  const artwork={...fixture.payload!.artworks[0]!,titleJa:undefined,creatorJa:undefined};
  assert.equal(await localizeArtwork(db,{GALLERY_AI:ai},artwork,now,true,false),artwork);
  assert.equal(calls,0);
  const budget={GALLERY_AI:ai,GALLERY_AI_MONTHLY_CENTS:'1'};
  assert.equal((await localizeArtwork(db,budget,artwork,now,true,false)).titleJa,'日本語の作品名');
  assert.equal((await localizeArtwork(db,budget,artwork,now,true,false,true)).titleJa,'日本語の作品名');
  assert.equal(calls,1);
  const second={...artwork,id:'2'.repeat(64),title:'Another work'};
  assert.equal((await localizeArtwork(db,budget,second,now,true,false)).titleJa,'日本語の作品名');
  const third={...artwork,id:'3'.repeat(64),title:'Third work'};
  assert.equal(await localizeArtwork(db,budget,third,now,true,false),third);
  assert.equal(calls,2);
});

test('raises the generation ceiling and never caches a length-truncated explanation',async()=>{
  const {db,sqlite}=storage();
  let maxCompletionTokens=0,calls=0;
  const artwork={...fixture.payload!.artworks[0]!,description:'A landscape painting from the late nineteenth century.',descriptionJa:undefined};
  const partial='作品は十九世紀末の風景画で、自然の光と色彩を丁寧な筆致で描いています。所蔵館の記録によると';
  const ai={run:async(_model:string,input:unknown)=>{
    calls++;
    maxCompletionTokens=(input as {max_completion_tokens:number}).max_completion_tokens;
    return {choices:[{finish_reason:'length',message:{content:JSON.stringify({descriptionJa:partial})}}]};
  }};
  const budget={GALLERY_AI:ai,GALLERY_AI_MONTHLY_CENTS:'1'};
  const first=await localizeArtwork(db,budget,artwork,now,false,true);
  assert.equal(first.descriptionJa,undefined);
  assert.equal(maxCompletionTokens,512);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM gallery_localizations WHERE json IS NOT NULL').get()?.count,0);
  const second=await localizeArtwork(db,budget,artwork,new Date(now.getTime()+3600_000),false,true);
  assert.equal(second.descriptionJa,undefined);
  assert.equal(calls,2);
});

test('repairs only invalid explanation cache entries and keeps normal and long explanations isolated',async()=>{
  const {db,sqlite}=storage();
  const artwork={...fixture.payload!.artworks[0]!,description:'A landscape painting from the late nineteenth century.',descriptionJa:undefined};
  const source=JSON.stringify({title:artwork.title,creator:artwork.creator,year:artwork.creationDate,
    institution:artwork.institution,region:artwork.country,description:artwork.description});
  const oldKey=await sha256Hex(new TextEncoder().encode(['v2','@cf/zai-org/glm-4.7-flash',artwork.id,0,1,source].join('\n')));
  const oldPartial='作品は十九世紀末の風景画で、自然の光と色彩を丁寧な筆致で描いています。所蔵館の記録によると';
  sqlite.prepare('INSERT INTO gallery_localizations VALUES(?,?,?)').run(oldKey,JSON.stringify({titleJa:'既存の題名',descriptionJa:oldPartial}),Math.floor(now.getTime()/1000)+86400*100);
  let calls=0;
  const normal='作品は明るい色彩を用いた風景画で、作者は自然の移ろいを丁寧な筆致で表現しています。展示館に所蔵され、十九世紀末に制作されたと考えられます。画面には穏やかな空と遠くまで続く丘が描かれ、細やかな色の重なりから当時の風景への関心が伝わります。';
  const long=normal.repeat(3);
  const ai={run:async(_model:string,input:unknown)=>{
    calls++;
    if((input as {max_completion_tokens:number}).max_completion_tokens>512){
      const sent=JSON.parse((input as {messages:Array<{role:string;content:string}>}).messages[1]!.content) as {data:{category:string;tags:string[];description:string}};
      assert.equal(sent.data.category,'fine-art');
      assert.deepEqual(sent.data.tags,['landscape']);
      assert.equal(sent.data.description,'短い日本語原典');
    }
    return {response:JSON.stringify({descriptionJa:(input as {max_completion_tokens:number}).max_completion_tokens>512?long:normal})};
  }};
  const budget={GALLERY_AI:ai,GALLERY_AI_MONTHLY_CENTS:'1'};
  const fixed=await localizeArtwork(db,budget,artwork,now,false,true);
  assert.equal(fixed.descriptionJa,normal);
  assert.equal(fixed.titleJa,artwork.titleJa);
  assert.equal(calls,1);
  assert.equal(sqlite.prepare('SELECT json FROM gallery_localizations WHERE cache_key=?').get(oldKey)?.json,
    JSON.stringify({titleJa:'既存の題名',descriptionJa:oldPartial}));
  const artworkWithShortExplanation={...artwork,descriptionJa:'短い日本語原典',tags:['landscape'],category:'fine-art' as const};
  const ignored=await localizeArtwork(db,budget,artworkWithShortExplanation,now,false,false,false,true);
  assert.equal(ignored.descriptionJa,'短い日本語原典');
  assert.equal(calls,1);
  const detailed=await localizeArtwork(db,budget,artworkWithShortExplanation,now,false,true,false,true);
  assert.equal(detailed.descriptionJa,long);
  assert.ok(Array.from(detailed.descriptionJa!).length<=500);
  assert.equal(calls,2);
  assert.equal((await localizeArtwork(db,budget,artworkWithShortExplanation,now,false,true,false,true)).descriptionJa,long);
  assert.equal(calls,2);
  const standardAgain=await localizeArtwork(db,budget,artwork,now,false,true);
  assert.equal(standardAgain.descriptionJa,normal);
  assert.equal(calls,2);
});

test('keeps a title-only long-description cache usable when explanation generation fails',async()=>{
  const {db,sqlite}=storage();
  const artwork={...fixture.payload!.artworks[0]!,titleJa:undefined,creatorJa:undefined,
    descriptionJa:'短い日本語原典',tags:['landscape'],category:'fine-art' as const};
  const source=JSON.stringify({title:artwork.title,creator:artwork.creator,year:artwork.creationDate,
    institution:artwork.institution,region:artwork.country,description:artwork.descriptionJa,category:artwork.category,tags:artwork.tags});
  const key=await sha256Hex(new TextEncoder().encode(['v1-long-description','@cf/zai-org/glm-4.7-flash',artwork.id,1,1,source].join('\n')));
  sqlite.prepare('INSERT INTO gallery_localizations VALUES(?,?,?)').run(key,JSON.stringify({titleJa:'保存済み題名'}),Math.floor(now.getTime()/1000)+86400*100);
  let calls=0;
  const result=await localizeArtwork(db,{GALLERY_AI_MONTHLY_CENTS:'1',GALLERY_AI:{run:async()=>{calls++;return null;}}},
    artwork,now,true,true,false,true);
  assert.equal(result.titleJa,'保存済み題名');
  assert.equal(result.descriptionJa,'短い日本語原典');
  assert.equal(calls,1);
});

test('only v2 details opt into expanded AI, cache successful responses and fall back to a short caption',async()=>{
  const {db,sqlite,bucket}=storage();
  const work={...fixture.payload!.artworks[0]!,descriptionJa:undefined,description:'A landscape.'};
  const time=Math.floor(now.getTime()/1000);
  sqlite.prepare('INSERT INTO gallery_assets VALUES(?,?,?,?,?,?)').run(work.image.id,'work.jpg',400,250,1000,time+3600);
  sqlite.prepare('INSERT INTO gallery_artworks VALUES(?,?,?,?)').run(work.id,work.image.id,JSON.stringify(work),time);
  const short='光の移り変わりを題材にした風景画です。'.repeat(5);
  const expanded=short.repeat(4);
  const calls:number[]=[];
  let failLong=true;
  const ai={run:async(_model:string,input:unknown)=>{
    const tokens=(input as {max_completion_tokens:number}).max_completion_tokens;
    calls.push(tokens);
    if(tokens>512&&failLong)throw Error('offline');
    return {response:JSON.stringify({descriptionJa:tokens>512?expanded:short})};
  }};
  const env={DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true',GALLERY_AI:ai,GALLERY_AI_MONTHLY_CENTS:'2000'};
  const request=async(v2:boolean,detail:boolean,enable:boolean,date=now)=>{
    const query=new URLSearchParams({artwork:work.id,translate:'0',ai:enable?'1':'0'});
    if(detail)query.set('detail','1');
    const result=await readGallery(env,gallerySelection(query,v2)!,date,async()=>{throw Error('unexpected upstream');});
    return result.payload as typeof fixture.payload;
  };
  assert.equal((await request(true,true,false))?.descriptionLong,work.description);
  assert.deepEqual(calls,[]);
  assert.equal((await request(false,true,true))?.artworks[0]?.descriptionJa,short);
  assert.equal((await request(true,false,true))?.descriptionLong,undefined);
  assert.equal((await request(true,true,true))?.descriptionLong,short);
  assert.deepEqual(calls,[512,1280]);
  failLong=false;
  const retry=new Date(now.getTime()+3600_000);
  sqlite.prepare('UPDATE gallery_assets SET expires_at=?').run(time+7200);
  const detail=await request(true,true,true,retry);
  assert.equal(detail?.descriptionLong,expanded);
  assert.equal(detail?.descriptionLongAi,true);
  assert.ok(detail?.artworks[0]?.qr);
  assert.ok(Buffer.byteLength(detail!.artworks[0]!.descriptionJa!)<=512);
  assert.deepEqual(await request(true,true,true,retry),detail);
  assert.equal((await request(false,true,true,retry))?.descriptionLong,undefined);
  assert.deepEqual(calls,[512,1280,1280]);
  assert.equal(sqlite.prepare('SELECT reserved_microusd FROM gallery_ai_budget').get()?.reserved_microusd,12000);
  sqlite.prepare('UPDATE gallery_artworks SET json=?').run(JSON.stringify({...work,descriptionJa:expanded}));
  assert.equal((await request(true,true,true,retry))?.descriptionLongAi,false);
  assert.equal((await request(true,true,true,retry))?.descriptionLong,expanded);
  assert.deepEqual(calls,[512,1280,1280]);
});

test('uses real route auth protocol with synthetic metadata, conditional limits and image body',async()=>{
  const token='G'.repeat(43),env={MODE:'fixture',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};
  const catalog='https://pixovue.example/v1/pixovue/scenes/gallery';
  assert.equal((await handle(new Request(catalog),env,now)).status,401);
  const get=(url:string)=>handle(new Request(url,{headers:{Authorization:'Bearer '+token}}),env,now);
  const metadata=await get(catalog+'?theme=mixed');
  assert.equal(metadata.status,200);
  const body=await metadata.json() as typeof fixture;
  assert.equal(body.payload?.artworks.length,3);
  assert.equal(body.payload?.exhibitions.length,2);
  assert.ok(body.payload?.artworks.every(work=>work.qr===undefined));
  const exhibited=await (await get(catalog+'?exhibition=colour-studies')).json() as typeof fixture;
  assert.equal(exhibited.payload?.artworks.length,2);
  const detail=await (await get(catalog+'?artwork='+body.payload!.artworks[0]!.id+'&detail=1')).json() as typeof fixture;
  assert.equal(detail.payload?.artworks.length,1);
  assert.ok(detail.payload?.artworks[0]?.qr);
  assert.equal(detail.payload?.descriptionLong,undefined);
  const v2=catalog.replace('/v1/','/v2/');
  const expanded=await (await get(v2+'?artwork='+body.payload!.artworks[0]!.id+'&detail=1')).json() as typeof fixture;
  assert.deepEqual(expanded.payload?.artworks,detail.payload?.artworks);
  assert.ok(Array.from(expanded.payload!.descriptionLong!).length>=300);
  assert.equal(expanded.payload?.descriptionLongAi,false);
  assert.ok(Buffer.byteLength(JSON.stringify(expanded))<32768);
  assert.equal((await get(catalog+'?detail=1')).status,400);
  for(const work of body.payload!.artworks){
    const img=await get('https://pixovue.example/v1/pixovue/gallery/assets/'+work.image.id+'.jpg');
    assert.equal(img.headers.get('Content-Type'),'image/jpeg');
    assert.deepEqual(galleryJpegSize(new Uint8Array(await img.arrayBuffer())),{width:work.image.width,height:work.image.height});
  }
});

test('imports eligible work, caches catalog and pinned lookup, and isolates provider errors',async()=>{
  const {db,sqlite,bucket,objects}=storage();
  const bytes=await sample();
  let calls=0;
  const fetcher:typeof fetch=async input=>{
    calls++;
    const url=new URL(String(input));
    if(url.hostname==='api.artic.edu')return Response.json({data:[
      {id:101,title:'Synthetic artwork',image_id:'12345678-abcd',is_public_domain:true,artwork_type_title:'Painting',artist_title:'Synthetic Artist',date_display:'1890'},
      {id:102,title:'Closed rights',image_id:'12345678-abce',is_public_domain:false},
    ]});
    if(url.hostname==='www.artic.edu')return new Response(bytes,{headers:{'content-type':'image/jpeg'}});
    return new Response(null,{status:503});
  };
  const env={DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true'};
  const query=gallerySelection(new URLSearchParams('theme=fine-art&providers=aic,met'))!;
  const first=await readGallery(env,query,now,fetcher);
  const payload=first.payload as {artworks:Array<{id:string;image:{id:string}}>}|null;
  assert.equal(first.status,'partial');
  assert.equal(payload?.artworks.length,1);
  assert.equal(objects.size,1);
  const token='G'.repeat(43);
  const imageRoute='https://pixovue.example/v1/pixovue/gallery/assets/'+payload!.artworks[0]!.image.id+'.jpg';
  const routeEnv={...env,MODE:'live',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};
  const asset=await handle(new Request(imageRoute,{headers:{Authorization:'Bearer '+token}}),routeEnv,now);
  assert.equal(asset.status,200);
  assert.deepEqual(new Uint8Array(await asset.arrayBuffer()),bytes);
  const conditional=await handle(new Request(imageRoute,{headers:{Authorization:'Bearer '+token,'If-None-Match':asset.headers.get('ETag')!}}),routeEnv,now);
  assert.equal(conditional.status,304);
  const oldCalls=calls;
  assert.equal(JSON.stringify(await readGallery(env,query,new Date(now.getTime()+1000),fetcher)),JSON.stringify(first));
  assert.equal(calls,oldCalls);
  const pinned=gallerySelection(new URLSearchParams({artwork:payload!.artworks[0]!.id}))!;
  assert.equal(JSON.stringify((await readGallery(env,pinned,now,fetcher)).payload),JSON.stringify(first.payload));
  const detail=gallerySelection(new URLSearchParams({artwork:payload!.artworks[0]!.id,detail:'1'}))!;
  const work=(await readGallery(env,detail,now,fetcher)).payload as typeof fixture.payload;
  assert.ok(work?.artworks[0]?.qr);
  assert.equal(calls,oldCalls);
  const translated=await readGallery({...env,GALLERY_AI_MONTHLY_CENTS:'2000',GALLERY_AI:{run:async()=>
    ({choices:[{message:{content:'{"titleJa":"合成の風景"}'}}]})}},detail,now,fetcher);
  assert.equal((translated.payload as typeof fixture.payload)?.artworks[0]?.titleJa,'合成の風景');
  assert.equal(sqlite.prepare("SELECT failures FROM gallery_provider_status WHERE provider='met'").get()?.failures,1);
  const mixed=gallerySelection(new URLSearchParams('theme=mixed&providers=aic,met'))!;
  const failedProviders:typeof fetch=async()=>new Response(null,{status:503});
  const warm=await readGallery(env,mixed,new Date(now.getTime()+12_000),failedProviders);
  const cached=warm.payload as typeof fixture.payload;
  assert.equal(warm.status,'partial');
  assert.deepEqual(cached?.artworks.map(art=>art.id),[payload!.artworks[0]!.id]);
  const expired=new Date(now.getTime()+16*86400_000);
  await pruneGalleryAssets(db,bucket,expired);
  assert.equal(objects.size,0);
  const callsBeforeRestore=calls;
  const restored=(await readGallery(env,pinned,expired,fetcher)).payload as typeof fixture.payload;
  assert.equal(restored?.artworks[0]?.id,payload!.artworks[0]!.id);
  assert.equal(restored?.artworks[0]?.image.id,payload!.artworks[0]!.image.id);
  assert.equal(objects.size,1);
  assert.equal(calls,callsBeforeRestore+1);
  assert.ok((await readGallery(env,detail,expired,fetcher)).payload);
  assert.equal(calls,callsBeforeRestore+1);
});

test('mixed catalog keeps works from multiple valid providers when one provider image fails',async()=>{
  const {db,bucket}=storage();
  const [metBytes,clevelandBytes]=await Promise.all([sample(0),sample(1)]);
  const fetcher:typeof fetch=async input=>{
    const url=new URL(String(input));
    if(url.hostname==='api.artic.edu')return Response.json({data:[{
      id:701,title:'AIC painting fixture',image_id:'aic-image',is_public_domain:true,
      artwork_type_title:'Painting',artist_title:'AIC Artist',date_display:'1890',
    }]});
    if(url.hostname==='www.artic.edu')return new Response('image unavailable',{status:503});
    if(url.hostname==='collectionapi.metmuseum.org'&&url.pathname.endsWith('/search'))
      return Response.json({objectIDs:[702]});
    if(url.hostname==='collectionapi.metmuseum.org')return Response.json({
      objectID:702,title:'Met painting fixture',objectName:'Painting',classification:'Paintings',
      medium:'Oil on canvas',isPublicDomain:true,artistDisplayName:'Met Artist',objectDate:'1891',
      primaryImageSmall:'https://images.metmuseum.org/CRDImages/aa/web-large/met-fixture.jpg',
    });
    if(url.hostname==='images.metmuseum.org')return new Response(metBytes,{headers:{'content-type':'image/jpeg'}});
    if(url.hostname==='openaccess-api.clevelandart.org')return Response.json({data:[{
      id:703,title:'Cleveland painting fixture',type:'Painting',creation_date:'1892',share_license_status:'CC0',
      creators:[{description:'Cleveland Artist'}],images:{web:{url:'https://openaccess-cdn.clevelandart.org/703/web.jpg',width:400,height:250}},
    }]});
    if(url.hostname==='openaccess-cdn.clevelandart.org')return new Response(clevelandBytes,{headers:{'content-type':'image/jpeg'}});
    return new Response(null,{status:503});
  };
  const selection=gallerySelection(new URLSearchParams('theme=mixed&providers=aic,met,cleveland'))!;
  const result=await readGallery({DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true'},selection,now,fetcher);
  const payload=result.payload as typeof fixture.payload;
  assert.ok(payload);
  assert.ok(payload.artworks.length>=2);
  assert.ok(payload.artworks.some(work=>work.provider==='met'));
  assert.ok(payload.artworks.some(work=>work.provider==='cleveland'));
  assert.ok(payload.artworks.every(work=>work.provider!=='aic'));
});

test('backs off recovery, rejects a changed image, and prunes older work sources',async()=>{
  const {db,sqlite,bucket,objects}=storage();
  const bytes=await sample();
  const replacement=await sample(1);
  const provider={id:'aic',imageHosts:['example.org'],search:async()=>[]};
  const original=candidate('aic','101');
  const response=(jpeg:Uint8Array<ArrayBuffer>)=>new Response(jpeg,{headers:{'Content-Type':'image/jpeg'}});
  const image=await cacheArtworkImage(db,bucket,provider,original,now,async()=>response(bytes));
  assert.ok(image);
  const id='f'.repeat(64);
  await saveGalleryWork(db,{...original,id,image,fetchedAt:now.toISOString()},original,now);
  const expired=new Date(now.getTime()+16*86400_000);
  await pruneGalleryAssets(db,bucket,expired);
  let calls=0;
  const fetchChanged:typeof fetch=async()=>{calls++;return response(replacement);};
  assert.equal(await restoreGalleryWork(db,bucket,id,[],expired,fetchChanged,false),null);
  const concurrent=await Promise.all([
    restoreGalleryWork(db,bucket,id,[provider],expired,fetchChanged,false),
    restoreGalleryWork(db,bucket,id,[provider],expired,fetchChanged,false),
  ]);
  assert.deepEqual(concurrent,[null,null]);
  assert.equal(calls,1);
  assert.equal(objects.size,0);
  assert.equal(await restoreGalleryWork(db,bucket,id,[provider],new Date(expired.getTime()+1_000),fetchChanged,false),null);
  assert.equal(calls,1);
  const retry=new Date(expired.getTime()+61_000);
  const day=retry.toISOString().slice(0,10);
  sqlite.prepare('UPDATE gallery_restore_budget SET attempts=24 WHERE day=?').run(day);
  assert.equal(await restoreGalleryWork(db,bucket,id,[provider],retry,fetchChanged,false),null);
  assert.equal(calls,1);
  await pruneGalleryWorkSources(db,new Date(now.getTime()+181*86400_000));
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS total FROM gallery_work_sources').get()?.total,0);
});

test('retries shared R2 cleanup after a failed publication or an expired object deletion',async()=>{
  const {db,sqlite,bucket,objects}=storage();
  const bytes=await sample();
  const provider={id:'aic',imageHosts:['example.org'],search:async()=>[]};
  const work=candidate('aic','101');
  const fetcher:typeof fetch=async()=>new Response(bytes,{headers:{'Content-Type':'image/jpeg'}});
  const offlineDb={...db,batch:async()=>{throw new Error('D1 publication failed');}} as unknown as D1Database;
  await assert.rejects(cacheArtworkImage(offlineDb,bucket,provider,work,now,fetcher),/D1 publication failed/u);
  const orphan=[...objects.keys()][0]!;
  const active=await cacheArtworkImage(db,bucket,provider,work,now,fetcher);
  assert.ok(active);
  const current=sqlite.prepare('SELECT object_key FROM gallery_assets WHERE id=?').get(active.id)?.object_key as string;
  assert.notEqual(orphan,current);
  const nextDay=new Date(now.getTime()+86400_000);
  const offlineBucket={...bucket,delete:async()=>{throw new Error('R2 unavailable');}} as unknown as R2Bucket;
  await assert.rejects(pruneGalleryAssets(db,offlineBucket,nextDay),/R2 unavailable/u);
  assert.equal(sqlite.prepare('SELECT count(*) AS total FROM gallery_asset_deletions').get()?.total,1);
  await pruneGalleryAssets(db,bucket,nextDay);
  assert.deepEqual([...objects.keys()],[current]);
  const afterExpiry=new Date(now.getTime()+16*86400_000);
  await assert.rejects(pruneGalleryAssets(db,offlineBucket,afterExpiry),/R2 unavailable/u);
  assert.equal(sqlite.prepare('SELECT count(*) AS total FROM gallery_assets').get()?.total,0);
  await pruneGalleryAssets(db,bucket,afterExpiry);
  assert.equal(objects.size,0);
});

test('v2 excludes recent works from the private response without creating scopes or upstream calls',async()=>{
  const {db,sqlite,bucket}=storage();
  const token='X'.repeat(43),env={MODE:'live',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token),
    DB:db,GALLERY_IMAGES:bucket,PIXOVUE_GALLERY_ENABLED:'true'};
  const url='https://pixovue.example/v2/pixovue/scenes/gallery?theme=mixed&providers=met,aic&translate=0';
  let calls=0;
  const get=(path:string)=>handle(new Request(path,{headers:{Authorization:'Bearer '+token}}),env,now,
    async()=>{calls++;return new Response(null,{status:503});});
  const time=now.getTime()/1000;
  const saved=Array.from({length:26},(_,i)=>{
    const id=(i+1).toString(16).padStart(4,'0')+'0'.repeat(60);
    const provider=i===24?'cleveland':i%2?'aic':'met';
    const work={...fixture.payload!.artworks[0]!,id,provider,providerId:String(i),title:'Synthetic lake '+i,
      image:{id,width:640,height:400}};
    sqlite.prepare('INSERT INTO gallery_assets VALUES(?,?,?,?,?,?)').run(id,'test/'+id,640,400,100,i===25?time-1:time+1000);
    sqlite.prepare('INSERT INTO gallery_artworks VALUES(?,?,?,?)').run(id,id,JSON.stringify(work),time);
    return work;
  });
  const scope=await hashToken('v2/mixed/aic,met/');
  sqlite.prepare('INSERT INTO scene_scoped_cache(scene,scope_key,json,expires_at,last_access) VALUES(?,?,?,?,?)')
    .run('gallery',scope,JSON.stringify({...fixture,payload:{artworks:saved.slice(0,6),exhibitions:[]}}),time+3600,time);
  const seen=saved.slice(0,6).map(w=>w.id.slice(0,4));
  for(let round=0;round<3;round++){
    const res=await get(url+'&skip='+seen.join(''));
    assert.equal(res.status,200);
    const batch=(await res.json() as typeof fixture).payload!.artworks;
    assert.equal(batch.length,6);
    for(const work of batch){
      assert.ok(saved.slice(6,24).some(w=>w.id===work.id));
      assert.ok(!seen.includes(work.id.slice(0,4)));
      seen.push(work.id.slice(0,4));
    }
    assert.equal(new Set(batch.map(w=>w.provider)).size,2);
  }
  assert.equal(calls,0);
  assert.equal(sqlite.prepare('SELECT count(*) AS n FROM scene_scoped_cache').get()!.n,1);
  // Discovery can be unavailable or rate-limited while retained images are
  // still live. The saved pool must work without triggering a refresh.
  sqlite.prepare('UPDATE scene_scoped_cache SET json=?1 WHERE scene=?2').run(
    JSON.stringify({...fixture,status:'unavailable',payload:null}),'gallery');
  const fallback=await (await get(url+'&skip='+seen.slice(0,6).join(''))).json() as typeof fixture;
  assert.equal(fallback.status,'partial');
  assert.equal(fallback.payload?.artworks.length,6);
  assert.equal(calls,0);
  assert.equal((await get(url.replace('/v2/','/v1/')+'&skip=abcd')).status,400);
  for(const bad of ['','1','ABCD','xxx1','0000&skip=1234','0000'.repeat(39),'1234&artwork='+'a'.repeat(64)])
    assert.equal((await get(url+'&skip='+bad)).status,400);
});
