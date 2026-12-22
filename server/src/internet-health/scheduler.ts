import type { D1Database,D1PreparedStatement } from '@cloudflare/workers-types';
import { aggregateWindow } from './aggregate.ts';
import { selectCohort, cohortVersion, parseProbes, type Probe } from './cohort.ts';
import { REGISTRY, validateMeasurementMetadata } from './registry.ts';
import { AtlasClient, AtlasHttpError } from './atlas-client.ts';
import { evaluateRegion } from './baseline-store.ts';
import { atlasCircuit, claimJob, clearAtlasFailure, completeJobStatement, deferJob, publishSnapshot, recordAtlasFailure,pruneAtlas,reserveAtlasTick } from './store.ts';
import type { InternetHealthPayload, RegionHealth, CountryHealth } from './contract.ts';

const COUNTRIES = ['JP', 'KR', 'TW', 'SG', 'AU', 'US'] as const;
const WINDOW = 900;
const MAX_CALLS = 18;

export interface AtlasEnv {
  DB?: D1Database;
  MODE?: string;
  ATLAS_ENABLED?: string;
  ATLAS_USAGE_CONFIRMED?: string;
  ATLAS_PERSONAL_NONCOMMERCIAL?: string;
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
  return env.MODE === 'live' && !!env.DB && env.ATLAS_ENABLED === 'true'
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

async function refreshOneCountry(client: AtlasClient, db: D1Database, now: number, fence:{jobKey:string;owner:string}): Promise<void> {
  const rows = await db.prepare(`SELECT country,MAX(checked_at) AS checked_at,MAX(selected_at) AS selected_at FROM atlas_probe_pages
    GROUP BY country ORDER BY checked_at,country`).all<{ country: string; checked_at: number;selected_at:number }>();
  const due = new Set(rows.results.filter(row => now - row.checked_at >= 86400).map(row => row.country));
  const have = new Set(rows.results.map(row => row.country));
  const country = COUNTRIES.find(value => !have.has(value)) ?? COUNTRIES.find(value => due.has(value));
  if (!country) return;
  const countryRow=rows.results.find(row=>row.country===country);
  const previously = await db.prepare('SELECT version,af,probe_id,asn FROM atlas_cohort WHERE country=?1')
    .bind(country).all<{ version:string;af:number; probe_id:number; asn:number }>();
  const weekly=!countryRow||now-countryRow.selected_at>=7*86400;
  if(!previously.results.length&&countryRow&&!weekly){
    await db.prepare(`UPDATE atlas_probe_pages SET checked_at=?2 WHERE country=?1
      AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?3 AND owner=?4 AND state='leased' AND lease_until>?2)`)
      .bind(country,now,fence.jobKey,fence.owner).run();
    return;
  }
  const ids=[...new Set(previously.results.map(item=>item.probe_id))];
  const raw = await client.get(`/probes/?${query(ids.length&&!weekly?{id__in:ids.join(','),page_size:'500'}:{country_code:country,page_size:'500'})}`);
  const records=raw&&typeof raw==='object'&&!Array.isArray(raw)&&Array.isArray((raw as Record<string,unknown>).results)
    ? (raw as {results:unknown[]}).results.filter((row):row is Record<string,unknown>=>typeof row==='object'&&row!==null&&!Array.isArray(row)) : [];
  const writes:D1PreparedStatement[]=[];
  for (const af of [4, 6] as const) {
    const established = previously.results.filter(item => item.af === af);
    if(established.length&&!weekly){
      const priorVersion=established[0]!.version;
      const validPrior:typeof established=[];
      for(const prior of established){
        const row=records.find(value=>value.id===prior.probe_id);
        if(!row){validPrior.push(prior);continue;} // Keep its previous metadata timestamp; quality degrades after 24/48h.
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
    }else{
      const probes=selectCohort(raw,country,af,now,20,4),version=cohortVersion(probes,af);
      for(const prior of established)writes.push(db.prepare(`DELETE FROM atlas_cohort WHERE version=?1 AND country=?2 AND af=?3 AND probe_id=?4
        AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?5 AND owner=?6 AND state='leased' AND lease_until>?7)`)
        .bind(prior.version,country,af,prior.probe_id,fence.jobKey,fence.owner,now));
      for(const probe of probes)writes.push(db.prepare(`INSERT INTO atlas_cohort(version,country,af,probe_id,asn,metadata_at)
        SELECT ?1,?2,?3,?4,?5,?6 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?7 AND owner=?8 AND state='leased' AND lease_until>?6)
        ON CONFLICT(version,country,af,probe_id) DO NOTHING`).bind(version,country,af,probe.id,probe.asn,now,fence.jobKey,fence.owner));
    }
    writes.push(db.prepare(`INSERT INTO atlas_probe_pages(country,af,checked_at,selected_at)
      SELECT ?1,?2,?3,?4 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?5 AND owner=?6 AND state='leased' AND lease_until>?3)
      ON CONFLICT(country,af) DO UPDATE SET checked_at=excluded.checked_at,selected_at=excluded.selected_at`)
      .bind(country,af,now,weekly?now:countryRow?.selected_at??now,fence.jobKey,fence.owner));
  }
  if(writes.length)await db.batch(writes);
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
  for (const country of COUNTRIES) {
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

/*
 * Each root result and its region baseline/state update are committed in one
 * D1 batch guarded by the shard lease owner. No measurement row is exposed.
 */
async function pollShard(client:AtlasClient,db:D1Database,countries:readonly string[],windowEnd:number,now:number,
                         jobKey:string,owner:string,deadline:number):Promise<D1PreparedStatement[]>{
  const writes:D1PreparedStatement[]=[];
  for(const country of countries)for(const af of [4,6] as const){
    if(Date.now()>=deadline||client.usage.calls>=MAX_CALLS)break;
    const cohort=await currentProbes(db,country,af,now);
    if(!cohort)continue;
    const aggregates=[];
    for(const measurement of REGISTRY.filter(item=>item.af===af)){
      if(Date.now()>=deadline||client.usage.calls>=MAX_CALLS)break;
      const ids=cohort.probes.map(probe=>probe.id);if(!ids.length)continue;
      const latest=await client.get(`/measurements/${measurement.id}/latest/?${query({probe_ids:ids.join(','),versions:'10',lookback_days:'1',public_only:'true'})}`);
      aggregates.push(aggregateWindow({country,measurement,probes:cohort.probes,cohortVersion:cohort.version,latest,
        windowStart:windowEnd-WINDOW,windowEnd,complete:true,metadataAt:cohort.metadataAt,now}));
    }
    if(aggregates.length!==3)continue;
    const evaluation=await evaluateRegion(db,aggregates,country,af,cohort.version,windowEnd,now,{jobKey,owner,now});
    writes.push(...evaluation.statements);
    for(const value of evaluation.aggregates){
      const reason=value.reason;
      const candidate=(value.candidate==='rtt'?1:value.candidate==='loss'?2:0)+(evaluation.excludeFromBaseline?4:0);
      const evidence=JSON.stringify({coverage:value.expected?value.reporting/value.expected:0,reason,
        measurementErrors:value.measurementErrors,invalid:value.invalid,conflicts:value.conflicts,unsupported:value.unsupported});
      writes.push(db.prepare(`INSERT INTO atlas_windows(window_end,country,af,msm,cohort_version,expected,reporting,asns,sent,received,
        rtt_p50,rtt_p95,quality,reason,max_timestamp,candidate,evidence_json)
        SELECT ?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17
        WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?18 AND owner=?19 AND state='leased' AND lease_until>?20)
        ON CONFLICT(country,af,msm,cohort_version,window_end) DO NOTHING`).bind(windowEnd,country,af,value.msm,cohort.version,
        value.expected,value.reporting,value.asns,value.sent,value.received,value.p50,value.p95,value.quality,value.reason,value.maxTimestamp,
        candidate,evidence,jobKey,owner,now));
    }
  }
  return writes;
}

/** Scheduled-only reader. It is deliberately inert until all three explicit consent gates are set. */
export async function atlasPoll(env: AtlasEnv, now: Date, fetcher: typeof fetch = fetch, deadline = Date.now() + 35_000): Promise<void> {
  if (!permitted(env)) return;
  const db = env.DB;
  const nowSec = Math.floor(now.getTime() / 1000);
  const wallStart=Date.now();
  if (await atlasCircuit(db, nowSec) > 0 || Date.now() >= deadline) return;
  const phase = Math.floor(nowSec / 300) % 3;
  const shard = (phase + 2) % 3;
  const windowEnd = Math.floor(nowSec / WINDOW) * WINDOW - (phase === 0 ? WINDOW : 0);
  const jobKey = `atlas:${windowEnd}:${shard}`;
  const job = await claimJob(db, jobKey, windowEnd, shard, nowSec);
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
    stage='registry';
    await refreshOneRegistry(client, db, calcNow(), fence);
    if (client.usage.calls >= MAX_CALLS || Date.now() >= deadline-8_000){await completeJobStatement(db,job,calcNow()).run();return;}
    stage='cohort';
    await refreshOneCountry(client, db, calcNow(), fence);
    const registry = await db.prepare('SELECT msm FROM atlas_registry WHERE valid=1 AND next_check>?1').bind(calcNow())
      .all<{ msm: number }>();
    if (registry.results.length < REGISTRY.length || Date.now() >= deadline-8_000){await completeJobStatement(db,job,calcNow()).run();return;}
    // Fixed two-country shards: 4 country/AF groups × 3 roots = at most 12 GETs.
    const countries = COUNTRIES.slice(shard * 2, shard * 2 + 2);
    const execNow=calcNow();
    stage='results';
    const writes=await pollShard(client,db,countries,windowEnd,execNow,jobKey,job.owner,deadline-8_000);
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
    if (phase === 0&&Date.now()<deadline){stage='publish';await publishIfComplete(db, Date.now()+now.getTime()-wallStart, windowEnd, { jobKey, owner: job.owner });}
    stage='cleanup';
    await clearAtlasFailure(db, new Date(Date.now()+now.getTime()-wallStart),job);
  } catch (error) {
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
