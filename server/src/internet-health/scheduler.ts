import type { D1Database,D1PreparedStatement } from '@cloudflare/workers-types';
import { aggregateWindow } from './aggregate.ts';
import { selectCohort, cohortVersion, parseProbes, type Probe } from './cohort.ts';
import { REGISTRY, validateMeasurementMetadata } from './registry.ts';
import { AtlasClient, AtlasBudgetError, AtlasHttpError } from './atlas-client.ts';
import { evaluateRegion } from './baseline-store.ts';
import { atlasCircuit, claimJob, clearAtlasFailure, completeJobStatement, deferJob, publishSnapshot, recordAtlasFailure,pruneAtlas,reserveAtlasTick,reserveAtlasExtraWrites } from './store.ts';
import type { InternetHealthPayload, RegionHealth, CountryHealth } from './contract.ts';
import { WORLD_COUNTRIES } from './world-countries.ts';
import { publishWorldSummary } from './world.ts';

const PRIORITY_COUNTRIES = ['JP', 'KR', 'TW', 'SG', 'AU', 'US'] as const;
const WORLD_REGION_SEEDS=['DE','BR','ZA','AE','IN','ID','CA','NZ','EG','MX','KE','TR','PH','AR','NG','SA','VN','CL','GH','PK','TH','CO','TZ','MA'] as const;
const WORLD_ORDER = [...PRIORITY_COUNTRIES,...WORLD_REGION_SEEDS.filter(country=>!(PRIORITY_COUNTRIES as readonly string[]).includes(country)),
  ...WORLD_COUNTRIES.filter(country => !(PRIORITY_COUNTRIES as readonly string[]).includes(country)&&!(WORLD_REGION_SEEDS as readonly string[]).includes(country))];
const WINDOW = 900;
const MAX_CALLS = 15;

export interface AtlasEnv {
  DB?: D1Database;
  MODE?: string;
  ATLAS_ENABLED?: string;
  ATLAS_USAGE_CONFIRMED?: string;
  ATLAS_PERSONAL_NONCOMMERCIAL?: string;
  ATLAS_SOURCE_MODE?: string;
}

export function failureTag(error:unknown,stage:string):string{
  if(error instanceof AtlasHttpError)return `http-${error.status}`;
  if(error instanceof Error){
    if(error.name==='AbortError')return `timeout-${stage}`;
    if(error instanceof TypeError){
      const message=error.message.toLowerCase();
      const kind=message.includes('illegal invocation')||message.includes('incorrect this')?'illegal-invocation'
        :message.includes('fetch failed')?'fetch-failed'
        :message.includes('invalid url')?'invalid-url'
        :/tls|certificate|cert/.test(message)?'tls-cert'
        :/dns|resolve|network/.test(message)?'network-dns'
        :/redirect/.test(message)?'redirect':'other';
      return `transport-${kind}-${stage}`;
    }
    if(error instanceof SyntaxError)return `json-${stage}`;
    if(/redirect/i.test(error.message))return `redirect-${stage}`;
    if(/byte budget|tick budget/i.test(error.message))return `budget-${stage}`;
  }
  return `${stage}-failed`;
}

function permitted(env: AtlasEnv): env is AtlasEnv & { DB: D1Database } {
  return env.MODE === 'live' && !!env.DB && env.ATLAS_SOURCE_MODE!=='stream' && env.ATLAS_ENABLED === 'true'
    && env.ATLAS_USAGE_CONFIRMED === 'true' && env.ATLAS_PERSONAL_NONCOMMERCIAL === 'true';
}

const query = (pairs: Record<string, string>) => new URLSearchParams(pairs).toString();
const asIso = (seconds: number) => new Date(seconds * 1000).toISOString().replace('.000Z', 'Z');

async function refreshOneRegistry(client: AtlasClient, db: D1Database, now: number, fence:{jobKey:string;owner:string}): Promise<void> {
  const candidate = await db.prepare('SELECT msm FROM atlas_registry WHERE next_check<=?1 ORDER BY next_check,msm LIMIT 2')
    .bind(now).all<{ msm: number }>();
  const knownRows = await db.prepare('SELECT msm FROM atlas_registry').all<{ msm: number }>();
  const allKnown = new Set(knownRows.results.map(row => row.msm));
  const dueIds = new Set(candidate.results.map(row => row.msm));
  const due = REGISTRY.filter(item => dueIds.has(item.id));
  if (due.length) {
    for (const item of due) {
      const valid = Number(await client.preflight(item));
      await db.prepare(`INSERT INTO atlas_registry(msm,root,af,target,interval,valid,checked_at,next_check)
        SELECT ?1,?2,?3,?4,?5,?6,?7,?8 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?9 AND owner=?10 AND state='leased' AND lease_until>?7)
        ON CONFLICT(msm) DO UPDATE SET root=excluded.root,af=excluded.af,
        target=excluded.target,interval=excluded.interval,valid=excluded.valid,checked_at=excluded.checked_at,next_check=excluded.next_check`)
        .bind(item.id, item.root, item.af, item.target, item.interval, valid, now, now + 86400,fence.jobKey,fence.owner).run();
    }
  }
  const missing = REGISTRY.filter(item => !allKnown.has(item.id));
  // First-time setup is also capped at two registry GETs per tick.
  for (const item of missing.slice(0, Math.max(0, 2 - due.length))) {
    const valid = Number(await client.preflight(item));
    await db.prepare(`INSERT INTO atlas_registry(msm,root,af,target,interval,valid,checked_at,next_check)
      SELECT ?1,?2,?3,?4,?5,?6,?7,?8 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?9 AND owner=?10 AND state='leased' AND lease_until>?7)
      ON CONFLICT(msm) DO NOTHING`)
      .bind(item.id, item.root, item.af, item.target, item.interval, valid, now, now + 86400,fence.jobKey,fence.owner).run();
  }
}

type CohortCandidate={id:number;country:string;af:4|6;asn:number;metadataAt:number};
type CandidateMap=Record<string,{v4:CohortCandidate[];v6:CohortCandidate[]}>;
function emptyCandidateMap(countries:readonly string[]):CandidateMap{return Object.fromEntries(countries.map(cc=>[cc,{v4:[],v6:[]}])) as CandidateMap;}
function boundedCandidates(values:readonly CohortCandidate[],country:string,af:4|6,metadataAt:number):CohortCandidate[]{
  const unique=new Map<number,CohortCandidate>();
  for(const value of values)if(value.country===country&&value.af===af&&Number.isSafeInteger(value.id)&&Number.isSafeInteger(value.asn)&&value.asn>0)unique.set(value.id,{...value,metadataAt});
  const counts=new Map<number,number>(),out:CohortCandidate[]=[];
  for(const value of [...unique.values()].sort((a,b)=>a.asn-b.asn||a.id-b.id)){
    const count=counts.get(value.asn)??0;if(count>=4)continue;counts.set(value.asn,count+1);out.push(value);if(out.length===20)break;
  }
  return out;
}
function isRecord(value:unknown):value is Record<string,unknown>{return typeof value==='object'&&value!==null&&!Array.isArray(value);}
function validCandidateMap(value:unknown,countries:readonly string[]):value is CandidateMap{
  if(!isRecord(value)||Object.keys(value).length!==countries.length||countries.some(cc=>!Object.hasOwn(value,cc)))return false;
  for(const country of countries){
    const entry=value[country];if(!isRecord(entry)||!Array.isArray(entry.v4)||!Array.isArray(entry.v6))return false;
    for(const [af,key] of [[4,'v4'],[6,'v6']] as const){
      const list=entry[key] as unknown[];if(list.length>20)return false;const ids=new Set<number>(),counts=new Map<number,number>();
      for(const candidate of list){
        if(!isRecord(candidate)||candidate.country!==country||candidate.af!==af||!Number.isSafeInteger(candidate.id)||
           !Number.isSafeInteger(candidate.asn)||Number(candidate.asn)<=0||!Number.isSafeInteger(candidate.metadataAt))return false;
        const id=Number(candidate.id),asn=Number(candidate.asn);if(ids.has(id))return false;ids.add(id);
        const count=(counts.get(asn)??0)+1;if(count>4)return false;counts.set(asn,count);
      }
    }
  }
  return true;
}
function validNextPage(raw:string,page:number,countries:readonly string[]):boolean{
  try{
    const url=new URL(raw,'https://atlas.ripe.net');
    return url.origin==='https://atlas.ripe.net'&&url.pathname==='/api/v2/probes/'&&
      url.searchParams.get('country_code__in')===countries.join(',')&&url.searchParams.get('page_size')==='500'&&
      url.searchParams.get('page')===String(page+1)&&url.searchParams.get('is_public')==='true'&&url.searchParams.get('status')==='1';
  }catch{return false;}
}

async function refreshKnownCountry(client: AtlasClient, db: D1Database, country:string,now: number, fence:{jobKey:string;owner:string}): Promise<void> {
  const rows = await db.prepare(`SELECT country,MAX(checked_at) AS checked_at,MAX(selected_at) AS selected_at FROM atlas_probe_pages
    WHERE country=?1 GROUP BY country`).bind(country).all<{ country: string; checked_at: number;selected_at:number }>();
  const countryRow=rows.results.find(row=>row.country===country);
  const previously = await db.prepare('SELECT version,af,probe_id,asn FROM atlas_cohort WHERE country=?1')
    .bind(country).all<{ version:string;af:number; probe_id:number; asn:number }>();
  const ids=[...new Set(previously.results.map(item=>item.probe_id))];
  if(!ids.length){
    await db.prepare(`UPDATE atlas_probe_pages SET checked_at=?2 WHERE country=?1
      AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?3 AND owner=?4 AND state='leased' AND lease_until>?2)`)
      .bind(country,now,fence.jobKey,fence.owner).run();
    return;
  }
  const raw = await client.get(`/probes/?${query({id__in:ids.join(','),page_size:'500',is_public:'true'})}`);
  const records=raw&&typeof raw==='object'&&!Array.isArray(raw)&&Array.isArray((raw as Record<string,unknown>).results)
    ? (raw as {results:unknown[]}).results.filter((row):row is Record<string,unknown>=>typeof row==='object'&&row!==null&&!Array.isArray(row)) : [];
  const writes:D1PreparedStatement[]=[];
  for (const af of [4, 6] as const) {
    const established = previously.results.filter(item => item.af === af);
    if(established.length){
      const priorVersion=established[0]!.version;
      const validPrior:typeof established=[];
      for(const prior of established){
        const row=records.find(value=>value.id===prior.probe_id);
        if(!row){
          writes.push(db.prepare(`DELETE FROM atlas_cohort WHERE version=?1 AND country=?2 AND af=?3 AND probe_id=?4
            AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?5 AND owner=?6 AND state='leased' AND lease_until>?7)`)
            .bind(prior.version,country,af,prior.probe_id,fence.jobKey,fence.owner,now));
          continue;
        }
        const address=row[`address_v${af}`],asn=row[`asn_v${af}`];
        const eligible=row.is_public===true&&row.country_code===country&&typeof address==='string'&&address.length>0&&asn===prior.asn;
        if(eligible)validPrior.push(prior);
        else writes.push(db.prepare(`DELETE FROM atlas_cohort WHERE version=?1 AND country=?2 AND af=?3 AND probe_id=?4 AND asn=?5
          AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?6 AND owner=?7 AND state='leased' AND lease_until>?8)`)
          .bind(prior.version,country,af,prior.probe_id,prior.asn,fence.jobKey,fence.owner,now));
      }
      const survivors=validPrior.map(prior=>({id:prior.probe_id,asn:prior.asn,country,af,metadataAt:now}));
      const nextVersion=validPrior.length===established.length?priorVersion:cohortVersion(survivors,af);
      for(const prior of validPrior)writes.push(db.prepare(`UPDATE atlas_cohort SET version=?5,metadata_at=?6
        WHERE version=?1 AND country=?2 AND af=?3 AND probe_id=?4 AND asn=?7
        AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?8 AND owner=?9 AND state='leased' AND lease_until>?6)`)
        .bind(prior.version,country,af,prior.probe_id,nextVersion,now,prior.asn,fence.jobKey,fence.owner));
    }
    writes.push(db.prepare(`INSERT INTO atlas_probe_pages(country,af,checked_at,selected_at)
      SELECT ?1,?2,?3,COALESCE((SELECT selected_at FROM atlas_probe_pages WHERE country=?1 AND af=?2),?3)
      WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?4 AND owner=?5 AND state='leased' AND lease_until>?3)
      ON CONFLICT(country,af) DO UPDATE SET checked_at=excluded.checked_at`)
      .bind(country,af,now,fence.jobKey,fence.owner));
  }
  if(writes.length)await db.batch(writes);
}

function mergeCandidatePage(current:CandidateMap,countries:readonly string[],raw:unknown,at:number):CandidateMap{
  const next={...current};
  for(const country of countries){
    const existing=next[country]??{v4:[],v6:[]};
    const parsed4=selectCohort(raw,country,4,at,20,4).map(p=>({id:p.id,country,af:4 as const,asn:p.asn!,metadataAt:at}));
    const parsed6=selectCohort(raw,country,6,at,20,4).map(p=>({id:p.id,country,af:6 as const,asn:p.asn!,metadataAt:at}));
    next[country]={v4:boundedCandidates([...existing.v4,...parsed4],country,4,at),v6:boundedCandidates([...existing.v6,...parsed6],country,6,at)};
  }
  return next;
}
async function commitMetadataGroup(db:D1Database,countries:readonly string[],candidates:CandidateMap,now:number,fence:{jobKey:string;owner:string}):Promise<boolean>{
  const placeholders=countries.map((_,index)=>`?${index+1}`).join(',');
  const old=await db.prepare(`SELECT COUNT(*) AS n FROM atlas_cohort WHERE country IN (${placeholders})`).bind(...countries).first<{n:number}>();
  const oldCount=old?.n??0,candidateCount=countries.reduce((sum,country)=>sum+(candidates[country]?.v4.length??0)+(candidates[country]?.v6.length??0),0);
  // Cohort rows touch the table plus the primary and secondary indexes. Include page/schedule indexes too.
  const extra=6*(oldCount+candidateCount)+7*countries.length;
  if(!await reserveAtlasExtraWrites(db,now,extra))return false;
  const writes:D1PreparedStatement[]=[];
  for(const country of countries)for(const af of [4,6] as const){
    const key=af===4?'v4':'v6',probes=candidates[country]?.[key]??[],version=cohortVersion(probes.map(p=>({id:p.id,country,af,asn:p.asn,metadataAt:now})),af);
    writes.push(db.prepare(`DELETE FROM atlas_cohort WHERE country=?1 AND af=?2
      AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?3 AND owner=?4 AND state='leased' AND lease_until>?5)`).bind(country,af,fence.jobKey,fence.owner,now));
    for(const probe of probes)writes.push(db.prepare(`INSERT INTO atlas_cohort(version,country,af,probe_id,asn,metadata_at)
      SELECT ?1,?2,?3,?4,?5,?6 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?7 AND owner=?8 AND state='leased' AND lease_until>?6)`)
      .bind(version,country,af,probe.id,probe.asn,now,fence.jobKey,fence.owner));
    writes.push(db.prepare(`INSERT INTO atlas_probe_pages(country,af,checked_at,selected_at) SELECT ?1,?2,?3,?3
      WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?4 AND owner=?5 AND state='leased' AND lease_until>?3)
      ON CONFLICT(country,af) DO UPDATE SET checked_at=excluded.checked_at,selected_at=excluded.selected_at`)
      .bind(country,af,now,fence.jobKey,fence.owner));
  }
  for(const country of countries)writes.push(db.prepare(`INSERT OR IGNORE INTO atlas_world_schedule(country,next_sample,last_attempt)
    SELECT ?1,0,0 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?2 AND owner=?3 AND state='leased' AND lease_until>?4)`)
    .bind(country,fence.jobKey,fence.owner,now));
  if(writes.length)await db.batch(writes);
  return true;
}

async function refreshWorldMetadata(client:AtlasClient,db:D1Database,now:number,fence:{jobKey:string;owner:string},limit:number):Promise<void>{
  for(let request=0;request<limit&&client.usage.calls<MAX_CALLS;request++){
    const scan=await db.prepare('SELECT countries,page,started_at,candidates_json FROM atlas_world_metadata_scan WHERE id=1')
      .first<{countries:string;page:number;started_at:number;candidates_json:string}>();
    let countries:string[],page=1,candidates:CandidateMap;
    if(scan){
      try{countries=JSON.parse(scan.countries) as string[];page=scan.page;candidates=JSON.parse(scan.candidates_json) as CandidateMap;}
      catch{await db.prepare(`DELETE FROM atlas_world_metadata_scan WHERE id=1 AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?3)`).bind(fence.jobKey,fence.owner,now).run();continue;}
      if(!Array.isArray(countries)||countries.length===0||countries.length>10||new Set(countries).size!==countries.length||
         countries.some(cc=>!WORLD_COUNTRIES.includes(cc))||!Number.isSafeInteger(page)||page<1||page>100_000||
         now-scan.started_at>86400||scan.started_at>now||!validCandidateMap(candidates,countries)){
        await db.prepare(`DELETE FROM atlas_world_metadata_scan WHERE id=1 AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?3)`)
          .bind(fence.jobKey,fence.owner,now).run();continue;
      }
    }else{
      const coverage=await db.prepare('SELECT country,MAX(selected_at) AS selected_at,MAX(checked_at) AS checked_at FROM atlas_probe_pages GROUP BY country')
        .all<{country:string;selected_at:number;checked_at:number}>();
      const byCountry=new Map(coverage.results.map(row=>[row.country,row]));
      const missing=WORLD_ORDER.filter(cc=>!byCountry.has(cc));
      const weekly=WORLD_ORDER.filter(cc=>{const row=byCountry.get(cc);return row&&now-row.selected_at>=7*86400;});
      if(missing.length)countries=missing.slice(0,10);
      else if(weekly.length)countries=weekly.slice(0,10);
      else {
        const daily=WORLD_ORDER.find(cc=>{const row=byCountry.get(cc);return row&&now-row.checked_at>=86400;});
        if(daily){await refreshKnownCountry(client,db,daily,now,fence);continue;}
        return;
      }
      candidates=emptyCandidateMap(countries);
    }
    const raw=await client.get(`/probes/?${query({country_code__in:countries.join(','),page_size:'500',page:String(page),is_public:'true',status:'1'})}`);
    if(!isRecord(raw)||!Array.isArray(raw.results)||(raw.next!==undefined&&raw.next!==null&&typeof raw.next!=='string'))throw new Error('invalid Atlas metadata page');
    const selectedSet=new Set(countries);
    for(const row of raw.results)if(!isRecord(row)||typeof row.country_code!=='string'||!selectedSet.has(row.country_code)||row.is_public!==true)
      throw new Error('out of scope Atlas metadata page');
    candidates=mergeCandidatePage(candidates,countries,raw,now);
    const next=raw.next!==null&&raw.next!==undefined&&raw.next!=='';
    if(next&&typeof raw.next==='string'&&!validNextPage(raw.next,page,countries))throw new Error('invalid Atlas metadata pagination');
    if(next){
      const encoded=JSON.stringify(candidates);
      if(new TextEncoder().encode(encoded).byteLength>40_000)throw new Error('Atlas metadata cursor too large');
      await db.prepare(`INSERT INTO atlas_world_metadata_scan(id,countries,page,started_at,candidates_json)
        SELECT 1,?1,?2,?3,?4 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?5 AND owner=?6 AND state='leased' AND lease_until>?3)
        ON CONFLICT(id) DO UPDATE SET countries=excluded.countries,page=excluded.page,started_at=excluded.started_at,candidates_json=excluded.candidates_json`)
        .bind(JSON.stringify(countries),page+1,now,encoded,fence.jobKey,fence.owner).run();
      continue;
    }
    const committed=await commitMetadataGroup(db,countries,candidates,now,fence);
    if(!committed){
      const encoded=JSON.stringify(candidates);
      if(new TextEncoder().encode(encoded).byteLength>40_000)throw new Error('Atlas metadata cursor too large');
      await db.prepare(`INSERT INTO atlas_world_metadata_scan(id,countries,page,started_at,candidates_json)
        SELECT 1,?1,?2,?3,?4 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?5 AND owner=?6 AND state='leased' AND lease_until>?3)
        ON CONFLICT(id) DO UPDATE SET countries=excluded.countries,page=excluded.page,started_at=excluded.started_at,candidates_json=excluded.candidates_json`)
        .bind(JSON.stringify(countries),page,scan?.started_at??now,encoded,fence.jobKey,fence.owner).run();
      break;
    }
    await db.prepare(`DELETE FROM atlas_world_metadata_scan WHERE id=1 AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?3)`)
      .bind(fence.jobKey,fence.owner,now).run();
    break; // One metadata group commit per tick keeps the conservative D1 write reservation valid.
  }
}

async function currentProbes(db: D1Database, country: string, af: 4 | 6, now: number): Promise<{ probes: Probe[]; version: string; metadataAt: number } | null> {
  const found = await db.prepare(`SELECT probe_id,asn,metadata_at,version FROM atlas_cohort
    WHERE country=?1 AND af=?2 ORDER BY probe_id`).bind(country, af)
    .all<{ probe_id: number; asn: number; metadata_at: number; version: string }>();
  if (!found.results.length) return null;
  const metadataAt = Math.min(...found.results.map(item => item.metadata_at));
  const version = found.results[0]!.version;
  if (found.results.some(item => item.version !== version) || now - metadataAt >= 48 * 3600) return null;
  return { metadataAt, version, probes: found.results.map(item => ({ id: item.probe_id, asn: item.asn,
    country, af, metadataAt })) };
}

async function publishIfComplete(db: D1Database, now: number, windowEnd: number, fence: {jobKey:string;owner:string}): Promise<void> {
  const rows = await db.prepare(`SELECT state.country,state.af,state.cohort_version,state.region_json FROM atlas_region_state state
    WHERE state.last_window=?1 AND EXISTS(SELECT 1 FROM atlas_cohort cohort WHERE cohort.country=state.country
      AND cohort.af=state.af AND cohort.version=state.cohort_version)`)
    .bind(windowEnd).all<{country:string;af:number;cohort_version:string;region_json:string}>();
  const metrics = await db.prepare('SELECT MAX(max_timestamp) AS as_of FROM atlas_windows WHERE window_end=?1')
    .bind(windowEnd).first<{as_of:number|null}>();
  const selected=await db.prepare('SELECT country,af FROM atlas_probe_pages').all<{country:string;af:number}>();
  const countries: CountryHealth[] = [];
  for (const country of PRIORITY_COUNTRIES) {
    const region = (af: 4|6): RegionHealth|null => {
      const found=rows.results.find(row=>row.country===country&&row.af===af);
      if(!found)return selected.results.some(item=>item.country===country&&item.af===af)
        ? {q:0,s:0,r:3,b:false,roots:[],lastKnownState:null,lastKnownAt:null} : null;
      try { const value=JSON.parse(found.region_json) as RegionHealth; return value; } catch { return null; }
    };
    countries.push({cc:country,v4:region(4),v6:region(6)});
  }
  const versions=[...new Set(rows.results.map(row=>row.cohort_version))].sort();
  let hash=0x811c9dc5;for(const char of versions.join('|')){hash^=char.charCodeAt(0);hash=Math.imul(hash,0x01000193)>>>0;}
  const payload: InternetHealthPayload = { schemaVersion: 1, revision: String(windowEnd), synthetic: false,
    cohortVersion: `atlas-${hash.toString(16).padStart(8,'0')}`, sourceLabel: 'RIPE Atlas (RIPE NCC)', sourceUrl: 'https://atlas.ripe.net/',
    windowStart: asIso(windowEnd - WINDOW), windowEnd: asIso(windowEnd), asOf: metrics?.as_of===null||metrics?.as_of===undefined?null:asIso(metrics.as_of), countries };
  await publishSnapshot(db, windowEnd, Math.floor(now / 1000), payload, fence);
}

async function seedWorldSchedule(db:D1Database,jobKey:string,owner:string,now:number):Promise<void>{
  await db.prepare(`INSERT OR IGNORE INTO atlas_world_schedule(country,next_sample,last_attempt)
    SELECT DISTINCT page.country,0,0 FROM atlas_probe_pages page
    WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until>?3)`)
    .bind(jobKey,owner,now).run();
}

type WorldCountryWork={country:string;v4:Awaited<ReturnType<typeof currentProbes>>;v6:Awaited<ReturnType<typeof currentProbes>>};
const worldSampleInterval=Math.ceil(WORLD_COUNTRIES.length/8)*300+300;
async function pollWorldBatch(client:AtlasClient,db:D1Database,now:number,windowEnd:number,jobKey:string,owner:string,
  deadline:number):Promise<{writes:D1PreparedStatement[];legacyCountries:string[]}>{
  const due=await db.prepare(`SELECT country,next_sample FROM atlas_world_schedule WHERE next_sample<=?1
    ORDER BY next_sample,country LIMIT 500`).bind(now).all<{country:string;next_sample:number}>();
  const dueSet=new Map(due.results.map(row=>[row.country,row.next_sample]));
  const allPriorityDue=PRIORITY_COUNTRIES.every(country=>dueSet.has(country));
  const ordered=(allPriorityDue?[...PRIORITY_COUNTRIES,...due.results.map(row=>row.country).filter(country=>!(PRIORITY_COUNTRIES as readonly string[]).includes(country))]
    :due.results.map(row=>row.country)).slice(0,8);
  const work:WorldCountryWork[]=[];
  for(const country of ordered){
    const [v4,v6]=await Promise.all([currentProbes(db,country,4,now),currentProbes(db,country,6,now)]);
    if(v4||v6)work.push({country,v4,v6});
  }
  const countriesWithCohort=new Set(work.map(item=>item.country));
  const available=MAX_CALLS-client.usage.calls;
  const cost=(items:WorldCountryWork[])=>[4,6].reduce((sum,af)=>sum+Math.ceil(items.filter(item=>af===4?item.v4:item.v6).length/5)*3,0);
  while(work.length&&cost(work)>available)work.pop();
  const aggregates=new Map<string,ReturnType<typeof aggregateWindow>[]>();
  for(const af of [4,6] as const){
    const family=work.filter(item=>af===4?item.v4:item.v6);
    for(let offset=0;offset<family.length;offset+=5){
      const batch=family.slice(offset,offset+5),measurementSet=REGISTRY.filter(item=>item.af===af);
      for(const measurement of measurementSet){
        if(Date.now()>=deadline-8_000||client.usage.calls>=MAX_CALLS)throw new AtlasBudgetError('Atlas tick deadline or call budget reached');
        const ids=batch.flatMap(item=>(af===4?item.v4:item.v6)!.probes.map(probe=>probe.id));
        const latest=await client.get(`/measurements/${measurement.id}/latest/?${query({probe_ids:ids.join(','),versions:'10',lookback_days:'1',public_only:'true'})}`);
        for(const item of batch){
          const cohort=(af===4?item.v4:item.v6)!;
          const aggregate=aggregateWindow({country:item.country,measurement,probes:cohort.probes,cohortVersion:cohort.version,latest,
            windowStart:windowEnd-WINDOW,windowEnd,complete:true,metadataAt:cohort.metadataAt,now});
          const key=`${item.country}:${af}`,existing=aggregates.get(key)??[];existing.push(aggregate);aggregates.set(key,existing);
        }
      }
    }
  }
  const writes:D1PreparedStatement[]=[],legacyCountries:string[]=[];
  const committedCountries=new Set(work.map(item=>item.country));
  for(const item of work)for(const af of [4,6] as const){
    const values=aggregates.get(`${item.country}:${af}`)??[];
    if(values.length!==3)continue;
    const evaluation=await evaluateRegion(db,values,item.country,af,values[0]!.cohortVersion,windowEnd,now,{jobKey,owner,now});
    writes.push(...evaluation.statements);
    const asOf=values.reduce<number|null>((max,value)=>value.maxTimestamp===null?max:max===null?value.maxTimestamp:Math.max(max,value.maxTimestamp),null);
    writes.push(db.prepare(`INSERT INTO atlas_world_region(country,af,window_end,fetched_at,as_of,region_json,cohort_version)
      SELECT ?1,?2,?3,?4,?5,?6,?7 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?8 AND owner=?9 AND state='leased' AND lease_until>?4)
      ON CONFLICT(country,af) DO UPDATE SET window_end=excluded.window_end,fetched_at=excluded.fetched_at,as_of=excluded.as_of,
      region_json=excluded.region_json,cohort_version=excluded.cohort_version WHERE atlas_world_region.window_end<=excluded.window_end`)
      .bind(item.country,af,windowEnd,now,asOf,JSON.stringify(evaluation.region),values[0]!.cohortVersion,jobKey,owner));
    for(const value of evaluation.aggregates){
      const candidate=(value.candidate==='rtt'?1:value.candidate==='loss'?2:0)+(evaluation.excludeFromBaseline?4:0);
      const evidence=JSON.stringify({coverage:value.expected?value.reporting/value.expected:0,reason:value.reason,measurementErrors:value.measurementErrors,
        invalid:value.invalid,conflicts:value.conflicts,unsupported:value.unsupported});
      writes.push(db.prepare(`INSERT INTO atlas_windows(window_end,country,af,msm,cohort_version,expected,reporting,asns,sent,received,
        rtt_p50,rtt_p95,quality,reason,max_timestamp,candidate,evidence_json)
        SELECT ?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17
        WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?18 AND owner=?19 AND state='leased' AND lease_until>?20)
        ON CONFLICT(country,af,msm,cohort_version,window_end) DO NOTHING`).bind(windowEnd,item.country,af,value.msm,value.cohortVersion,
        value.expected,value.reporting,value.asns,value.sent,value.received,value.p50,value.p95,value.quality,value.reason,value.maxTimestamp,
        candidate,evidence,jobKey,owner,now));
    }
  }
  // Preserve v1 only when its six priority regions were all sampled in the
  // exact same 15-minute bucket. The world rotation never implies sync.
  for(const country of PRIORITY_COUNTRIES)if(committedCountries.has(country)&&[4,6].every(af=>aggregates.get(`${country}:${af}`)?.length===3))legacyCountries.push(country);
  const interval=worldSampleInterval;
  const scheduled=new Set([...work.map(item=>item.country),...ordered.filter(country=>!countriesWithCohort.has(country))]);
  for(const country of scheduled)writes.push(db.prepare(`UPDATE atlas_world_schedule SET next_sample=?2,last_attempt=?3
    WHERE country=?1 AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?4 AND owner=?5 AND state='leased' AND lease_until>?3)`)
    .bind(country,now+interval,now,jobKey,owner));
  return {writes,legacyCountries};
}

/** Scheduled-only reader. It is deliberately inert until all three explicit consent gates are set. */
export async function atlasPoll(env: AtlasEnv, now: Date, fetcher: typeof fetch = fetch, deadline = Date.now() + 35_000): Promise<void> {
  if (!permitted(env)) return;
  const db = env.DB;
  const nowSec = Math.floor(now.getTime() / 1000);
  const wallStart=Date.now();
  if (await atlasCircuit(db, nowSec) > 0 || Date.now() >= deadline) return;
  const windowEnd = Math.floor(nowSec / WINDOW) * WINDOW;
  const jobKey = `atlas-world:${Math.floor(nowSec/300)}`;
  const job = await claimJob(db, jobKey, windowEnd, 0, nowSec);
  if (!job) return;
  if(!await reserveAtlasTick(db,nowSec)){
    await completeJobStatement(db,job,nowSec).run();
    return;
  }
  const client = new AtlasClient(fetcher, 8_000, Date.now, deadline);
  const calcNow=()=>Math.floor((now.getTime()+Date.now()-wallStart)/1000);
  let stage='prune';
  try {
    await pruneAtlas(db,now);
    const fence={jobKey,owner:job.owner};
    await seedWorldSchedule(db,jobKey,job.owner,calcNow());
    stage='registry';
    await refreshOneRegistry(client, db, calcNow(), fence);
    stage='cohort';
    await refreshWorldMetadata(client,db,calcNow(),fence,Math.min(3,Math.max(0,MAX_CALLS-client.usage.calls)));
    const registry = await db.prepare('SELECT msm FROM atlas_registry WHERE valid=1 AND next_check>?1').bind(calcNow())
      .all<{ msm: number }>();
    if (registry.results.length < REGISTRY.length || Date.now() >= deadline-8_000){
      if(Date.now()<deadline)await publishWorldSummary(db,calcNow(),{jobKey,owner:job.owner});
      await completeJobStatement(db,job,calcNow()).run();return;
    }
    const execNow=calcNow();
    stage='results';
    const {writes,legacyCountries}=await pollWorldBatch(client,db,execNow,windowEnd,jobKey,job.owner,deadline-8_000);
    if(Date.now()>=deadline)return;
    stage='commit';
    const committedAt=calcNow();
    // Invalidate an expired owner in the same transaction before applying
    // statements built while its lease was valid. The other statements all
    // require that exact owner and a leased job.
    writes.unshift(db.prepare(`UPDATE atlas_jobs SET state='failed',owner=NULL WHERE job_key=?1 AND owner=?2 AND state='leased' AND lease_until<=?3`)
      .bind(jobKey,job.owner,committedAt));
    writes.push(completeJobStatement(db,job,committedAt));
    const committed=await db.batch(writes);
    if(committed.at(-1)?.meta.changes!==1)return;
    if(Date.now()<deadline){stage='publish';await publishWorldSummary(db,Math.floor((Date.now()+now.getTime()-wallStart)/1000),{jobKey,owner:job.owner});}
    if(legacyCountries.length===PRIORITY_COUNTRIES.length&&Date.now()<deadline){stage='legacy-publish';await publishIfComplete(db, Date.now()+now.getTime()-wallStart, windowEnd, { jobKey, owner: job.owner });}
    stage='cleanup';
    await clearAtlasFailure(db, new Date(Date.now()+now.getTime()-wallStart),job);
  } catch (error) {
    if(error instanceof AtlasBudgetError){
      await completeJobStatement(db,job,calcNow()).run();
      return;
    }
    const retryAfter = error instanceof AtlasHttpError ? error.retryAfterSeconds : 0;
    const failures = await db.prepare('SELECT failures FROM atlas_control WHERE id=1').first<{ failures:number }>();
    const count = (failures?.failures ?? 0) + 1;
    const exponential = Math.min(21_600, 900 * 2 ** Math.min(4, Math.max(0, count - 1)));
    const delay = Math.max(exponential, retryAfter);
    const reason=failureTag(error,stage);
    await recordAtlasFailure(db, calcNow(), delay, reason,job);
    await deferJob(db, job, calcNow(), delay, reason);
  }
}
