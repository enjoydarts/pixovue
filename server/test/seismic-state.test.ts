import {test} from 'node:test';
import assert from 'node:assert/strict';
import {emptySeismicRecovery,mergeTsunami,mergeEarthquake,compactRecovery} from '../src/seismic-store.ts';
import type {TsunamiReport,TsunamiArea,EarthquakeEvent} from '../src/providers/seismic.ts';
const now=new Date('2026-12-21T04:00:00Z');
function area(code:string,kindCode:string,kind:string):TsunamiArea{return {code,kindCode,kind,name:`synthetic ${code}`,arrival:null,wave:null,observations:[]};}
function report(id:string,at:string,areas:TsunamiArea[],type='VTSE41',cancel=false):TsunamiReport{return {id,reportedAt:at,areas,type,cancel,comment:null};}
test('tsa​unami updates are per forecast area and observations do not clear warnings',()=>{
 const s=emptySeismicRecovery();
 mergeTsunami(s,report('one','2026-12-21T03:56:00Z',[area('310','51','津波警報'),area('311','52','大津波警報')]),now);
 mergeTsunami(s,report('one','2026-12-21T03:57:00Z',[area('310','50','津波警報解除')]),now);
 assert.equal(s.areas.find(a=>a.code==='310')?.active,false);assert.equal(s.areas.find(a=>a.code==='311')?.active,true);
 mergeTsunami(s,report('one','2026-12-21T03:58:00Z',[area('311','','観測情報')],'VTSE51'),now);
 assert.equal(s.areas.find(a=>a.code==='311')?.active,true);
 mergeTsunami(s,report('one','2026-12-21T03:55:00Z',[area('310','51','津波警報')]),now);
 assert.equal(s.areas.find(a=>a.code==='310')?.active,false);
 compactRecovery(s,new Date(now.getTime()+8*86400000));assert.equal(s.areas.some(a=>a.code==='311'&&a.active),true);
});
test('same-event cancellation cannot clear another earthquake tsunami warning',()=>{
 const s=emptySeismicRecovery();mergeTsunami(s,report('one','2026-12-21T03:56:00Z',[area('310','51','津波警報')]),now);mergeTsunami(s,report('two','2026-12-21T03:57:00Z',[area('310','52','大津波警報')]),now);
 mergeTsunami(s,report('one','2026-12-21T03:58:00Z',[], 'VTSE41',true),now);assert.equal(s.areas.find(a=>a.eventId==='two')?.active,true);assert.equal(s.areas.find(a=>a.eventId==='one')?.active,false);
});
test('earthquake revisions are independent by event and telegram type',()=>{
 const s=emptySeismicRecovery();const event:EarthquakeEvent={id:'one',reportedAt:'2026-12-21T03:56:00Z',occurredAt:null,hypocenter:null,depthKm:null,magnitude:null,maxIntensity:'4',observations:[],type:'VXSE51',cancel:false};
 mergeEarthquake(s,event,now);mergeEarthquake(s,{...event,type:'VXSE53',maxIntensity:'5弱'},now);mergeEarthquake(s,{...event,reportedAt:'2026-12-21T03:55:00Z',maxIntensity:'1'},now);mergeEarthquake(s,{...event,reportedAt:'2026-12-21T03:58:00Z',cancel:true},now);
 assert.equal(s.earthquakes.length,2);assert.equal(s.earthquakes.find(q=>q.type==='VXSE51')?.cancel,true);assert.equal(s.earthquakes.find(q=>q.type==='VXSE53')?.maxIntensity,'5弱');
});
