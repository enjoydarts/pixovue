import type { D1Database } from '@cloudflare/workers-types';
import { ATLAS_SOURCE_LABEL, ATLAS_SOURCE_URL, validRegion, type RegionHealth } from './contract.ts';
import { WORLD_COUNTRIES } from './world-countries.ts';

export type WorldSummaryFamily = [q:number,s:number,r:number,b:boolean,windowEnd:number,reporting:number];
export type WorldSummary = {
  schemaVersion:2; synthetic:boolean; sourceLabel:string; sourceUrl:string; fetchedAt:number;
  countries:Array<[cc:string,v4:WorldSummaryFamily|null,v6:WorldSummaryFamily|null]>;
};
export type WorldDetailFamily = {windowEnd:number;fetchedAt:number;asOf:number|null;region:RegionHealth};
export type WorldDetail = {
  schemaVersion:2; synthetic:boolean; sourceLabel:string; sourceUrl:string; cc:string;
  v4:WorldDetailFamily|null;v6:WorldDetailFamily|null;
};
type RegionRow={country:string;af:number;window_end:number;fetched_at:number;as_of:number|null;region_json:string;cohort_version:string};
type PageRow={country:string;af:number;has_cohort:number};

const sourceLabel=(synthetic:boolean)=>synthetic?`${ATLAS_SOURCE_LABEL} — SYNTHETIC`:ATLAS_SOURCE_LABEL;
const isAf=(value:number):value is 4|6=>value===4||value===6;
function validSummary(value:unknown,storedAt:number):value is WorldSummary {
  if(!value||typeof value!=='object'||Array.isArray(value))return false;
  const summary=value as Partial<WorldSummary>;
  const keys=Object.keys(value as Record<string,unknown>).sort();
  if(keys.join(',')!=='countries,fetchedAt,schemaVersion,sourceLabel,sourceUrl,synthetic')return false;
  if(summary.schemaVersion!==2||summary.synthetic!==false||summary.fetchedAt!==storedAt||summary.sourceUrl!==ATLAS_SOURCE_URL||
    summary.sourceLabel!==sourceLabel(false)||!Array.isArray(summary.countries)||summary.countries.length!==WORLD_COUNTRIES.length)return false;
  return summary.countries.every((row,index)=>{
    if(!Array.isArray(row)||row.length!==3||row[0]!==WORLD_COUNTRIES[index])return false;
    return [row[1],row[2]].every(family=>family===null||(Array.isArray(family)&&family.length===6&&
      Number.isInteger(family[0])&&family[0]>=0&&family[0]<=3&&Number.isInteger(family[1])&&family[1]>=0&&family[1]<=3&&
      Number.isInteger(family[2])&&family[2]>=0&&family[2]<=13&&typeof family[3]==='boolean'&&
      Number.isSafeInteger(family[4])&&family[4]>=0&&family[4]<=storedAt&&Number.isSafeInteger(family[5])&&family[5]>=0&&family[5]<=60&&
      (family[4]!==0?family[4]%900===0:true)&&(family[0]!==0||family[4]===0&&family[5]===0)));
  });
}
function parseRegion(value:string,af:4|6,windowEnd:number):RegionHealth|null {
  try {const region:unknown=JSON.parse(value);return validRegion(region,af,windowEnd)&&region!==null?region:null;}catch{return null;}
}
function reporting(region:RegionHealth):number{return region.roots.reduce((sum,root)=>sum+(Number.isSafeInteger(root[2])?root[2]:0),0);}
function family(row:RegionRow):WorldSummaryFamily|null {
  if(!isAf(row.af))return null;
  const region=parseRegion(row.region_json,row.af,row.window_end);
  return region?[region.q,region.s,region.r,region.b,row.window_end,reporting(region)]:null;
}
function makeSnapshot(now:number,regions:RegionRow[],pages:PageRow[]):WorldSummary {
  const byKey=new Map<string,RegionRow>(),selected=new Map<string,boolean>();
  for(const row of regions)if(isAf(row.af)&&WORLD_COUNTRIES.includes(row.country))byKey.set(`${row.country}:${row.af}`,row);
  for(const row of pages)if(isAf(row.af)&&WORLD_COUNTRIES.includes(row.country))selected.set(`${row.country}:${row.af}`,row.has_cohort===1);
  const countries= WORLD_COUNTRIES.map(cc=>{
    const f=(af:4|6):WorldSummaryFamily|null=>{
      const key=`${cc}:${af}`,row=byKey.get(key);
      if(row)return family(row);
      // A selected cohort has no completed window yet. q=0, r=3 (NoSamples).
      return selected.has(key)?[0,0,selected.get(key)?3:9,false,0,0]:null;
    };
    return [cc,f(4),f(6)] as [string,WorldSummaryFamily|null,WorldSummaryFamily|null];
  });
  return {schemaVersion:2,synthetic:false,sourceLabel:sourceLabel(false),sourceUrl:ATLAS_SOURCE_URL,fetchedAt:now,countries};
}

async function readSummaryInputs(db:D1Database,mode:'rest'|'stream'='rest'):Promise<{regions:RegionRow[];pages:PageRow[]}>{
  if(mode==='stream'){
    const rows=await db.prepare(`SELECT country,af,window_end,fetched_at,as_of,region_json,cohort_version
      FROM atlas_stream_region ORDER BY country,af LIMIT 500`).all<RegionRow>();
    const regions=rows.results??[];
    return {regions,pages:regions.map(row=>({country:row.country,af:row.af,has_cohort:1}))};
  }
  const [regions,pages]=await Promise.all([
    db.prepare(`SELECT w.country,w.af,w.window_end,w.fetched_at,w.as_of,w.region_json,w.cohort_version
      FROM atlas_world_region w WHERE EXISTS(SELECT 1 FROM atlas_cohort c
        WHERE c.country=w.country AND c.af=w.af AND c.version=w.cohort_version AND c.metadata_at=(
          SELECT MAX(current.metadata_at) FROM atlas_cohort current WHERE current.country=c.country AND current.af=c.af))
      ORDER BY w.country,w.af LIMIT 500`).all<RegionRow>(),
    db.prepare(`SELECT p.country,p.af,EXISTS(SELECT 1 FROM atlas_cohort c WHERE c.country=p.country AND c.af=p.af AND c.metadata_at=(
      SELECT MAX(current.metadata_at) FROM atlas_cohort current WHERE current.country=c.country AND current.af=c.af)) AS has_cohort
      FROM atlas_probe_pages p ORDER BY p.country,p.af LIMIT 500`).all<PageRow>(),
  ]);
  return {regions:regions.results??[],pages:pages.results??[]};
}

/** Publish only compact country aggregates. Raw probe identifiers never enter this table. */
export async function publishWorldSummary(db:D1Database,now:number,fence:{jobKey:string;owner:string},mode:'rest'|'stream'='rest'):Promise<boolean>{
  const inputs=await readSummaryInputs(db,mode);
  const payload=makeSnapshot(now,inputs.regions,inputs.pages),serialized=JSON.stringify(payload);
  if(new TextEncoder().encode(serialized).byteLength>30_000)throw new Error('world summary exceeds byte cap');
  const snapshotTable=mode==='stream'?'atlas_stream_snapshot':'atlas_world_snapshot';
  const result=await db.prepare(`INSERT INTO ${snapshotTable}(id,fetched_at,payload_json)
    SELECT 1,?1,?2 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?3 AND owner=?4
      AND state IN ('leased','done') AND lease_until>?1)
    ON CONFLICT(id) DO UPDATE SET fetched_at=excluded.fetched_at,payload_json=excluded.payload_json
    WHERE ${snapshotTable}.fetched_at<=excluded.fetched_at`).bind(now,serialized,fence.jobKey,fence.owner).run();
  return result.meta.changes===1;
}

export async function readWorldSummary(db:D1Database,now:number,mode:'rest'|'stream'='rest'):Promise<WorldSummary|null>{
  const snapshotTable=mode==='stream'?'atlas_stream_snapshot':'atlas_world_snapshot';
  const row=await db.prepare(`SELECT fetched_at,payload_json FROM ${snapshotTable} WHERE id=1`)
    .first<{fetched_at:number;payload_json:string}>();
  if(!row){const inputs=await readSummaryInputs(db,mode);if(!inputs.regions.length&&!inputs.pages.length)return null;return makeSnapshot(now,inputs.regions,inputs.pages);}
  if(row.fetched_at>now||now-row.fetched_at>7200)return null;
  try{
    const value:unknown=JSON.parse(row.payload_json);
    if(!validSummary(value,row.fetched_at)||new TextEncoder().encode(row.payload_json).byteLength>30_000)return null;
    return value;
  }catch{return null;}
}

export async function readWorldDetail(db:D1Database,cc:string,now:number,mode:'rest'|'stream'='rest'):Promise<WorldDetail|null>{
  const regionTable=mode==='stream'?'atlas_stream_region':'atlas_world_region';
  const rows=await db.prepare(`SELECT w.country,w.af,w.window_end,w.fetched_at,w.as_of,w.region_json,w.cohort_version
    FROM ${regionTable} w WHERE w.country=?1 AND (?2='stream' OR EXISTS(SELECT 1 FROM atlas_cohort c
      WHERE c.country=w.country AND c.af=w.af AND c.version=w.cohort_version AND c.metadata_at=(
        SELECT MAX(current.metadata_at) FROM atlas_cohort current WHERE current.country=c.country AND current.af=c.af))) ORDER BY w.af`).bind(cc,mode).all<RegionRow>();
  const values=new Map<number,WorldDetailFamily>();
  for(const row of rows.results??[]){
    if(!isAf(row.af)||!Number.isSafeInteger(row.window_end)||row.window_end<0||row.window_end>now||
      !Number.isSafeInteger(row.fetched_at)||row.fetched_at<row.window_end||row.fetched_at>now||
      (row.as_of!==null&&(!Number.isSafeInteger(row.as_of)||row.as_of<row.window_end-900||row.as_of>=row.window_end)))continue;
    const region=parseRegion(row.region_json,row.af,row.window_end);if(region)values.set(row.af,{windowEnd:row.window_end,fetchedAt:row.fetched_at,asOf:row.as_of,region});
  }
  return {schemaVersion:2,synthetic:false,sourceLabel:sourceLabel(false),sourceUrl:ATLAS_SOURCE_URL,cc,
    v4:values.get(4)??null,v6:values.get(6)??null};
}

export function worldFixture(now:Date):WorldSummary{
  const fetchedAt=Math.floor(now.getTime()/1000),sample:WorldSummaryFamily=[1,0,6,false,Math.floor(fetchedAt/900)*900,45];
  const examples:Record<string,[WorldSummaryFamily|null,WorldSummaryFamily|null]>={JP:[sample,[2,0,1,false,sample[4],24]],US:[[1,1,0,true,sample[4],60],null],
    DE:[[1,2,4,true,sample[4],48],null],GB:[[1,3,7,true,sample[4],43],null],AU:[[2,0,1,false,sample[4],24],null],BR:[null,null]};
  return {schemaVersion:2,synthetic:true,sourceLabel:sourceLabel(true),sourceUrl:ATLAS_SOURCE_URL,fetchedAt,
    countries:WORLD_COUNTRIES.map(cc=>[cc,...(examples[cc]??[null,null])] as [string,WorldSummaryFamily|null,WorldSummaryFamily|null])};
}
export function worldDetailFixture(cc:string,now:Date):WorldDetail{
  const summary=worldFixture(now),entry=summary.countries.find(row=>row[0]===cc)!;
  const mk=(value:WorldSummaryFamily|null,af:4|6):WorldDetailFamily|null=>value?{windowEnd:value[4],fetchedAt:summary.fetchedAt,asOf:null,
    region:{q:value[0] as RegionHealth['q'],s:value[1] as RegionHealth['s'],r:value[2] as RegionHealth['r'],b:value[3],
      roots:value[0]===1?(af===4?[1009,1004,1001]:[2009,2004,2001]).map(id=>{
        const perRoot=value[5]/3,expected=af===4?15:10,asnCount=af===4?4:3,sent=perRoot*3;
        return [id,expected,perRoot,asnCount,sent,sent,20,null,1,0];
      }):[],
      lastKnownState:null,lastKnownAt:null}}:null;
  return {schemaVersion:2,synthetic:true,sourceLabel:sourceLabel(true),sourceUrl:ATLAS_SOURCE_URL,cc,v4:mk(entry[1],4),v6:mk(entry[2],6)};
}
