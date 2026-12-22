import { isoSeconds, type Envelope } from '../types.ts';
import {ATLAS_SOURCE,ATLAS_SOURCE_LABEL,ATLAS_SOURCE_URL,type InternetHealthPayload,type RegionHealth,type RootTuple} from './contract.ts';

export function atlasFixture(now:Date):Envelope<InternetHealthPayload> {
  const end=Math.floor(now.getTime()/900_000)*900_000;
  const windowEnd=isoSeconds(new Date(end)),windowStart=isoSeconds(new Date(end-900_000));
  const v4:RegionHealth={q:1,s:0,r:6,b:false,roots:[
    [1009,20,15,4,45,44,22,null,1,0],
    [1004,20,15,4,45,45,17,null,1,0],
    [1001,20,15,4,45,43,25,null,1,0],
  ],lastKnownState:null,lastKnownAt:null};
  const v6:RegionHealth={q:2,s:0,r:1,b:false,roots:[
    [2009,20,8,2,24,24,18,null,2,1],
    [2004,20,8,2,24,23,20,null,2,1],
    [2001,20,8,2,24,24,23,null,2,1],
  ],lastKnownState:null,lastKnownAt:null};
  const normal:RegionHealth={...v4,s:1,r:0,b:true};
  const changedRoots:RootTuple[]=v4.roots.map((tuple,i)=>i<2?[tuple[0],20,15,4,45,44,64+i*4,null,1,0]:tuple);
  const watch:RegionHealth={...normal,s:2,roots:changedRoots};
  const suspected:RegionHealth={...watch,s:3,lastKnownState:3,lastKnownAt:windowEnd};
  const payload:InternetHealthPayload={schemaVersion:1,revision:`synthetic-${end}`,synthetic:true,cohortVersion:'sample-v1',
    sourceLabel:`${ATLAS_SOURCE_LABEL} — SYNTHETIC`,sourceUrl:ATLAS_SOURCE_URL,windowStart,windowEnd,
    asOf:isoSeconds(new Date(end-60_000)),countries:[
      {cc:'JP',v4,v6},{cc:'US',v4:normal,v6:null},{cc:'DE',v4:watch,v6:null},
      {cc:'GB',v4:suspected,v6:null},{cc:'AU',v4:{...v6,roots:v4.roots.map(tuple=>[tuple[0],20,8,2,24,24,23,null,2,1])},v6:null},
      {cc:'BR',v4:null,v6:null},
    ]};
  return {source:ATLAS_SOURCE,observedAt:windowEnd,fetchedAt:isoSeconds(now),expiresAt:isoSeconds(new Date(end+1_800_000)),status:'partial',payload};
}
