import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { compactRecovery, emptySeismicRecovery, loadRecovery, mergeTsunami } from '../src/seismic-store.ts';
import { compactTsunamiSnapshotV2, isOfficialTsunamiAreaCode, projectLegacyTsunamiCurrent, readGroup, readSeismicSnapshot } from '../src/providers/seismic.ts';
import { makeEnvelope } from '../src/types.ts';
import type { TsunamiReport } from '../src/providers/seismic.ts';

const fixture=JSON.parse(readFileSync(new URL('./fixtures/tsunami_cancel_race.json',import.meta.url),'utf8')) as {cases:{name:string;reports:TsunamiReport[];expected:{eventId:string;areaCode:string;active:boolean;canceled:boolean;reportedAt:string;tombstone:boolean;conflict?:boolean}}[]};
const now=new Date('2026-12-24T06:00:00Z');

test('shared TS-03 fixtures keep regionless cancellations terminal in either arrival order',()=>{
  for(const scenario of fixture.cases){
    const state=emptySeismicRecovery();for(const report of scenario.reports)mergeTsunami(state,report,now);
    const expected=scenario.expected,area=state.areas.find(item=>item.eventId===expected.eventId&&item.code===expected.areaCode);
    assert.ok(area,scenario.name);assert.equal(area.active,expected.active,scenario.name);assert.equal(area.canceled,expected.canceled,scenario.name);
    assert.equal(area.reportedAt,expected.reportedAt,scenario.name);assert.equal(Boolean(area.conflict),expected.conflict??false,scenario.name);assert.equal(state.tombstones.some(item=>item.eventId===expected.eventId),expected.tombstone,scenario.name);
  }
});

test('v1 D1 recovery migrates explicit cancellation records without dropping known active rows',async()=>{
  const old={version:1,earthquakes:[],reports:[{id:'20261224010000',reportedAt:'2026-12-24T01:03:00Z',type:'VTSE41',cancel:true,areas:[],comment:null}],areas:[{eventId:'20261224020000',reportedAt:'2026-12-24T02:00:00Z',reportType:'VTSE41',code:'310',name:'合成沿岸',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[],active:true,canceled:false,comment:null}],quake:{cursor:null,checkedAt:null,seen:[]},tsunami:{cursor:null,checkedAt:null,seen:[]}};
  const db={prepare(){return {bind(){return this;},async first(){return {revision:7,state_json:JSON.stringify(old)};}};}};
  const loaded=await loadRecovery(db as never);
  assert.equal(loaded.revision,7);assert.equal(loaded.state.version,2);
  assert.equal(loaded.state.tombstones[0]?.eventId,'20261224010000');
  assert.equal(loaded.state.tombstones[0]?.reportedAt,'2026-12-24T01:03:00Z');
  assert.equal(loaded.state.areas[0]?.active,true);
});

test('same forecast area on a different event remains independent',()=>{
  const state=emptySeismicRecovery();
  const area=(id:string,reportedAt:string):TsunamiReport=>({id,reportedAt,type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波注意報',kindCode:'51',arrival:null,wave:null,observations:[]}]});
  mergeTsunami(state,area('20261224030000','2026-12-24T03:00:00Z'),now);
  mergeTsunami(state,{id:'20261224030000',reportedAt:'2026-12-24T03:02:00Z',type:'VTSE41',cancel:true,comment:null,areas:[]},now);
  mergeTsunami(state,area('20261224030100','2026-12-24T03:01:00Z'),now);
  assert.equal(state.areas.find(item=>item.eventId==='20261224030000')?.active,false);assert.equal(state.areas.find(item=>item.eventId==='20261224030100')?.active,true);
});

test('same-time differing reports are flagged as conflict and do not overwrite known state',()=>{
  const state=emptySeismicRecovery();
  const base:TsunamiReport={id:'20261224040000',reportedAt:'2026-12-24T04:00:00Z',type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波注意報',kindCode:'51',arrival:null,wave:null,observations:[]}]};
  mergeTsunami(state,base,now);mergeTsunami(state,{...base,areas:[{...base.areas[0]!,kind:'津波警報',kindCode:'52'}]},now);
  assert.equal(state.areas[0]?.kindCode,'51');assert.equal(state.areas[0]?.conflict,true);assert.equal(state.conflicts,1);
});

test('same-time regionless cancellation wins and observations cannot clear it',()=>{
  const state=emptySeismicRecovery();
  const active:TsunamiReport={id:'20261224050000',reportedAt:'2026-12-24T05:00:00Z',type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}]};
  mergeTsunami(state,active,now);mergeTsunami(state,{...active,cancel:true,areas:[]},now);
  mergeTsunami(state,{...active,type:'VTSE51',reportedAt:'2026-12-24T05:01:00Z',areas:[{...active.areas[0]!,kind:'観測情報',kindCode:'',observations:[{name:'合成観測点',time:null,wave:'観測中'}]}]},now);
  assert.equal(state.areas[0]?.active,false);assert.equal(state.areas[0]?.canceled,true);assert.equal(state.areas[0]?.observations[0]?.name,'合成観測点');
});

test('older cancellation preserves a newer area version as conflict, then newer cancellation resolves it',()=>{
  const state=emptySeismicRecovery();
  mergeTsunami(state,{id:'20261224070000',reportedAt:'2026-12-24T05:59:00Z',type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}]},now);
  mergeTsunami(state,{id:'20261224070000',reportedAt:'2026-12-24T05:58:00Z',type:'VTSE41',cancel:true,comment:null,areas:[]},now);
  const area=state.areas.find(item=>item.eventId==='20261224070000');
  assert.equal(area?.active,true);assert.equal(area?.reportedAt,'2026-12-24T05:59:00Z');assert.equal(area?.conflict,true);
  assert.equal(state.tombstones.find(item=>item.eventId==='20261224070000')?.reportedAt,'2026-12-24T05:58:00Z');
  assert.equal(compactTsunamiSnapshotV2(state,'complete').coverage,'partial');
  mergeTsunami(state,{id:'20261224070000',reportedAt:'2026-12-24T06:00:00Z',type:'VTSE41',cancel:true,comment:null,areas:[]},now);
  assert.equal(area?.active,false);assert.equal(area?.reportedAt,'2026-12-24T06:00:00Z');assert.equal(area?.conflict,false);
  const resolved=compactTsunamiSnapshotV2(state,'complete');assert.equal(resolved.coverage,'complete');assert.equal(resolved.conflicts,1);assert.equal(resolved.unresolvedConflicts,0);
});

test('v2 snapshot retains synthetic active regions but flags unregistered codes as partial',()=>{
  const state=emptySeismicRecovery();
  const areas=Array.from({length:81},(_,index)=>({code:String(100+index),name:`合成沿岸${index}`,kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}));
  mergeTsunami(state,{id:'20261224060000',reportedAt:'2026-12-24T06:00:00Z',type:'VTSE41',cancel:false,comment:null,areas},now);
  const result=compactTsunamiSnapshotV2(state,'complete');
  assert.equal(result.current.length,81);assert.equal(result.decodedAreas,81);assert.equal(result.coverage,'partial');assert.ok(result.unknownAreas>0);assert.equal(result.truncated,false);
  const withCount=(count:number)=>{const candidate=emptySeismicRecovery();candidate.areas=Array.from({length:count},(_,index)=>({eventId:`synthetic-${index}`,reportedAt:'2026-12-24T06:00:00Z',reportType:'VTSE41',code:String(100+index),name:`合成沿岸${index}`,kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[],active:true,canceled:false,comment:null}));return compactTsunamiSnapshotV2(candidate,'complete');};
  const eighty=withCount(80),oneTwentyEight=withCount(128);
  assert.equal(eighty.current.length,80);assert.equal(eighty.coverage,'partial');assert.ok(eighty.unknownAreas>0);
  assert.equal(oneTwentyEight.current.length,128);assert.equal(oneTwentyEight.coverage,'partial');assert.ok(oneTwentyEight.unknownAreas>0);
  assert.ok(new TextEncoder().encode(JSON.stringify(result)).byteLength<28000);
  const envelope=makeEnvelope('dmdata',now.toISOString(),now,60,{version:2,earthquakes:{coverage:'complete',events:[]},tsunami:result,checkedAt:now.toISOString()},'ok');
  const envelopeBytes=new TextEncoder().encode(JSON.stringify(envelope)).byteLength;
  assert.ok(envelopeBytes<30000);assert.ok(envelopeBytes<32768);
  const legacy=projectLegacyTsunamiCurrent(state.areas);assert.equal(legacy.rows.length,80);assert.equal(legacy.truncated,true);
  const tooMany=emptySeismicRecovery();
  mergeTsunami(tooMany,{id:'20261224060100',reportedAt:'2026-12-24T05:59:00Z',type:'VTSE41',cancel:false,comment:null,areas:Array.from({length:129},(_,index)=>({code:String(100+index),name:`合成沿岸${index}`,kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}))},now);
  const partial=compactTsunamiSnapshotV2(tooMany,'complete');
  assert.equal(partial.current.length,128);assert.equal(partial.overflowAreas,1);assert.equal(partial.truncated,true);assert.equal(partial.coverage,'partial');assert.ok(partial.unknownAreas>0);
});

test('v2 66-region worst-case Japanese strings fit device char buffers and envelope budget',()=>{
  const state=emptySeismicRecovery(),longName='合成沿岸予報区域の名称'.repeat(10),longKind='津波警報の種類を示す合成情報'.repeat(5);
  const officialCodes=['100','101','102','110','111','120','200','201','202','210','220','230','240','250','300','310','311','312','320','321','330','340','341','350','360','361','370','380','390','391','400','500','510','520','521','522','530','540','550','551','560','570','580','590','600','601','610','700','701','710','711','712','720','730','731','740','750','751','760','770','771','772','773','800','801','802'];
  assert.equal(officialCodes.length,66);assert.ok(officialCodes.every(isOfficialTsunamiAreaCode));
  state.areas=officialCodes.map((code,index)=>({eventId:`20261224${String(index).padStart(6,'0')}`,reportedAt:'2026-12-24T05:59:00Z',reportType:'VTSE41',code,name:longName,kind:longKind,kindCode:'52',arrival:null,wave:null,observations:[],active:true,canceled:false,comment:null}));
  const tsunami=compactTsunamiSnapshotV2(state,'complete');
  assert.equal(tsunami.coverage,'complete');assert.equal(tsunami.current.length,66);assert.equal(tsunami.decodedAreas,66);
  for(const row of tsunami.current){assert.ok(new TextEncoder().encode(row.name).byteLength<96);assert.ok(new TextEncoder().encode(row.kind).byteLength<96);}
  assert.ok(new TextEncoder().encode(JSON.stringify(tsunami)).byteLength<28000);
});

test('v2 snapshot obeys device tombstone capacity and marks omitted cancellations partial',()=>{
  const state=emptySeismicRecovery();
  state.tombstones=Array.from({length:33},(_,index)=>({eventId:`cancel-${index}`,reportedAt:new Date(now.getTime()-index*1000).toISOString(),reportType:'VTSE41' as const}));
  const result=compactTsunamiSnapshotV2(state,'complete');
  assert.equal(result.tombstones.length,32);assert.equal(result.overflowAreas,1);assert.equal(result.returned,32);assert.equal(result.truncated,true);assert.equal(result.coverage,'partial');
});

test('expired cancellation and pruned tombstones cannot be replayed after seven days',()=>{
  const state=emptySeismicRecovery(),cancelAt=new Date(now.getTime()-6*86400000).toISOString();
  state.tombstones=Array.from({length:513},(_,index)=>({eventId:`cancel-${index}`,reportedAt:new Date(Date.parse(cancelAt)+index*1000).toISOString(),reportType:'VTSE41' as const}));
  const prunedEvent=state.tombstones[0]!;const watermark=new Date(prunedEvent.reportedAt).toISOString();
  compactRecovery(state,now);assert.equal(state.tombstones.length,512);assert.equal(state.tombstoneOverflow,1);assert.equal(state.recoveryWatermark,watermark);
  mergeTsunami(state,{id:prunedEvent.eventId,reportedAt:new Date(Date.parse(watermark)-1000).toISOString(),type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}]},now);
  assert.equal(state.areas.length,0);
  const old=emptySeismicRecovery();old.tombstones.push({eventId:'expired',reportedAt:new Date(now.getTime()-8*86400000).toISOString(),reportType:'VTSE41'});
  compactRecovery(old,now);mergeTsunami(old,{id:'expired',reportedAt:new Date(now.getTime()-8*86400000).toISOString(),type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}]},now);
  assert.equal(old.tombstones.length,0);assert.equal(old.areas.length,0);
});

test('three-page reads retain nextToken independently from the polling token',async()=>{
  const saved={cursor:null,resumeToken:null,checkedAt:null,seen:[] as string[]};let initialCalls=0;
  const list=(count:number,start:number,nextToken:string|null,nextPooling:string)=>({status:'ok',items:Array.from({length:count},(_,index)=>{const id=`synthetic-telegram-${start+index}`;return {id,url:`https://data.api.dmdata.jp/v1/${id}`,classification:'telegram.earthquake',format:'xml',head:{type:'VTSE41',test:false}};}),nextToken,nextPooling});
  const first=await readGroup('synthetic',['VTSE41'],now,now.getTime()-1000,async input=>{initialCalls++;const cursor=new URL(String(input)).searchParams.get('cursorToken');const page=cursor==='page-1'?1:cursor==='page-2'?2:0;return Response.json(list(40,page*40,`page-${page+1}`,'poll-1'));},saved);
  assert.equal(initialCalls,3);assert.equal(first.complete,false);assert.equal(first.items.length,120);assert.equal(first.resumeToken,'page-3');assert.equal(first.nextPolling,'poll-1');
  const continuation=await readGroup('synthetic',['VTSE41'],now,now.getTime()-1000,async input=>{const url=new URL(String(input));assert.equal(url.searchParams.get('cursorToken'),'page-3');assert.equal(url.searchParams.has('datetime'),false);return Response.json(list(10,120,null,'poll-2'));},{...saved,resumeToken:first.resumeToken});
  assert.equal(continuation.complete,true);assert.equal(continuation.items.length,10);assert.equal(continuation.resumeToken,null);assert.equal(continuation.nextPolling,'poll-2');
});

test('CAS retry merges a concurrent active region before returning and persisting v2',async()=>{
  let row:{revision:number;state_json:string}|null=null,saveAttempts=0;
  const concurrent=emptySeismicRecovery();
  mergeTsunami(concurrent,{id:'20261224055800',reportedAt:'2026-12-24T05:58:00Z',type:'VTSE41',cancel:false,comment:null,areas:[{code:'310',name:'合成沿岸A',kind:'津波警報',kindCode:'52',arrival:null,wave:null,observations:[]}]},now);
  const db={
    prepare(sql:string){let values:unknown[]=[];return {bind(...args:unknown[]){values=args;return this;},
      async first(){if(sql.startsWith('SELECT revision,state_json'))return row;if(sql.startsWith('SELECT 1 AS ready'))return {ready:1};return null;},
      async run(){if(sql.includes('INSERT INTO seismic_recovery')){saveAttempts++;if(saveAttempts===1){row={revision:1,state_json:JSON.stringify(concurrent)};return {meta:{changes:0}};}if(Number(values[3])!==row?.revision)return {meta:{changes:0}};row={revision:row.revision+1,state_json:String(values[1])};return {meta:{changes:1}};}return {meta:{changes:1}};}};},
    async batch(){return [];}
  };
  const xml='<Report xmlns="http://xml.kishou.go.jp/jmaxml1/"><Control><Status>通常</Status></Control><Head xmlns="http://xml.kishou.go.jp/jmaxml1/informationBasis1/"><EventID>20261224055900</EventID><ReportDateTime>2026-12-24T05:59:00Z</ReportDateTime><InfoType>取消</InfoType><Serial>1</Serial></Head><Body xmlns="http://xml.kishou.go.jp/jmaxml1/body/seismology1/"><Tsunami><Forecast/></Tsunami></Body></Report>';
  const result=await readSeismicSnapshot({DMDATA_API_KEY:'synthetic',DB:db as never},now,async input=>{
    const url=new URL(String(input));
    if(url.hostname==='api.dmdata.jp'){
      const tsunami=(url.searchParams.get('type')??'').includes('VTSE41');
      return Response.json({status:'ok',items:tsunami?[{id:'synthetic-telegram-0001',url:'https://data.api.dmdata.jp/v1/synthetic-telegram-0001',classification:'telegram.earthquake',format:'xml',head:{type:'VTSE41',test:false}}]:[]});
    }
    return new Response(xml,{headers:{'content-type':'application/xml'}});
  },2);
  assert.equal(saveAttempts,2);assert.equal(result?.payload?.version,2);
  if(result?.payload?.version!==2)throw new Error('expected v2 payload');
  assert.equal(result.payload.tsunami.current.find(item=>item.eventId==='20261224055800')?.active,true);
  assert.equal(result.payload.tsunami.tombstones.some(item=>item.eventId==='20261224055900'),true);
  const finalRow=row as {revision:number;state_json:string}|null;assert.ok(finalRow);const persisted=JSON.parse(finalRow.state_json) as ReturnType<typeof emptySeismicRecovery>;
  assert.equal(persisted.areas.find(item=>item.eventId==='20261224055800')?.active,true);
  assert.equal(persisted.tombstones.some(item=>item.eventId==='20261224055900'),true);
});
