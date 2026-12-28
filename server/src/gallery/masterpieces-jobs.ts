import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { galleryText, normalizeArtwork, sha256Hex, type GalleryCandidate, type GalleryProvider } from './model.ts';
import { isApprovedWikimediaThumbnail, materializeMasterpieceAsset } from './masterpieces-registry.ts';
import { fetchMasterpieceWikimedia, readMasterpieceThumbnailVariant, readMasterpieceWikimedia, scoreWikimediaCandidates, VERIFIED_MASTERPIECE_SEEDS,
  WikimediaBackoffError, WIKIMEDIA_MIN_INTERVAL_MS, type MasterpieceWikimediaCandidate } from './masterpieces-wikimedia.ts';

const daySeconds=86400;
const wikimediaProvider:GalleryProvider={
  id:'wikimedia', imageHosts:['thumb.wikimedia.org','upload.wikimedia.org'], search:async()=>[],
};
const qidPattern=/^Q[1-9][0-9]{0,15}$/u;

type ApprovedImage={
  image_key:string; qid:string; evidence_id:string;
  commons_pageid:number|string; revision_id:number|string; revision_sha1:string; file_timestamp:string;
  provider_object_id:string; source_url:string; image_url:string; artwork_json:string;
};

function thumbnailOnly(input:RequestInfo|URL):boolean {
  return isApprovedWikimediaThumbnail(input,wikimediaProvider.imageHosts);
}

function sameEvidence(image:ApprovedImage, latest:MasterpieceWikimediaCandidate):boolean {
  return latest.rights.classification==='manual-review'&&
    String(latest.commonsPageId)===String(image.commons_pageid)&&
    String(latest.commonsRevisionId)===String(image.revision_id)&&
    latest.sha1===image.revision_sha1&&
    Date.parse(latest.fileTimestamp??'')===Date.parse(image.file_timestamp)&&
    latest.sourcePageUrl===image.source_url;
}

function observation(candidate:MasterpieceWikimediaCandidate):string {
  return JSON.stringify({
    qid:candidate.qid,titleEn:galleryText(candidate.titleEn,160),titleJa:galleryText(candidate.titleJa,160),
    imageFile:galleryText(candidate.imageFile,240),pageId:candidate.commonsPageId,
    revisionId:candidate.commonsRevisionId,fileTimestamp:candidate.fileTimestamp,sha1:candidate.sha1,
    sourcePageUrl:candidate.sourcePageUrl,thumbnail:candidate.thumbnail,pageviews:candidate.pageviews,
    sitelinks:candidate.sitelinks,rights:candidate.rights.classification,
    reasons:candidate.rights.reasons.map(reason=>galleryText(reason,100)).slice(0,16),
  });
}

async function recordPendingArtwork(db:D1Database, candidate:MasterpieceWikimediaCandidate, time:number){
  const title=galleryText(candidate.titleEn??candidate.titleJa,160);
  const thumb=candidate.thumbnail;
  if(!title||candidate.rights.classification!=='manual-review'||!candidate.commonsPageId||
    !candidate.commonsRevisionId||!candidate.fileTimestamp||!candidate.sha1||
    !candidate.sourcePageUrl||!thumb||!thumbnailOnly(thumb.url))return;
  const canonical='wikidata:'+candidate.qid;
  const providerId=candidate.commonsPageId+':'+candidate.sha1;
  const imageKey=await sha256Hex(new TextEncoder().encode('commons/'+providerId+'/'+thumb.requestedWidth));
  const evidenceId=await sha256Hex(new TextEncoder().encode(imageKey+'/'+candidate.commonsRevisionId+'/'+candidate.fileTimestamp));
  const artworkId=await sha256Hex(new TextEncoder().encode('masterpieces/v1/'+canonical));
  const creator=candidate.creatorLabels[0];
  const rights=candidate.rights;
  const artwork={
    id:artworkId, provider:'wikimedia', providerId, title,
    titleJa:galleryText(candidate.titleJa,160)||undefined,
    creator:galleryText(creator?.en??creator?.ja,100)||undefined,
    creatorJa:galleryText(creator?.ja,100)||undefined, category:'fine-art',
    sourceUrl:candidate.sourcePageUrl, fetchedAt:new Date(time*1000).toISOString(),
    rights:{
      identifier:galleryText(rights.licenseShortName,100)||undefined,
      url:rights.licenseUrl, attribution:galleryText(rights.credit??rights.artist,250)||undefined,
    },
  };
  await db.batch([
    db.prepare(`INSERT OR IGNORE INTO gallery_masterworks(canonical_id,qid,creator_qid,score,work_json,state,created_at,updated_at)
      VALUES(?1,?2,?3,0,?4,'inactive',?5,?5)`)
      .bind(canonical,candidate.qid,creator?.qid??null,JSON.stringify({title,titleJa:artwork.titleJa}),time),
    db.prepare(`INSERT OR IGNORE INTO gallery_masterwork_images(image_key,canonical_id,provider,provider_object_id,profile,
      source_url,image_url,artwork_json,priority,active,current_evidence_id,created_at,updated_at)
      VALUES(?1,?2,'wikimedia',?3,?4,?5,?6,?7,0,0,?8,?9,?9)`)
      .bind(imageKey,canonical,providerId,'d1001-'+thumb.requestedWidth,candidate.sourcePageUrl,thumb.url,JSON.stringify(artwork),evidenceId,time),
    db.prepare(`INSERT OR IGNORE INTO gallery_rights_evidence(evidence_id,image_key,provider,provider_object_id,
      commons_pageid,revision_id,revision_sha1,file_timestamp,license_label,license_url,source_url,attribution,restrictions,
      review_status,policy_version,review_reason,created_at,updated_at)
      VALUES(?1,?2,'wikimedia',?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,'pending','masterpieces-v1',?13,?14,?14)`)
      .bind(evidenceId,imageKey,providerId,String(candidate.commonsPageId),String(candidate.commonsRevisionId),
        candidate.sha1,candidate.fileTimestamp,artwork.rights.identifier??null,artwork.rights.url??null,
        artwork.sourceUrl,artwork.rights.attribution??null,galleryText(rights.restrictions,250)||null,
        rights.reasons.map(reason=>galleryText(reason,100)).slice(0,8).join(', ')||null,time),
  ]);
}

export async function runMasterpieceJob(db:D1Database,bucket:R2Bucket,now:Date,fetcher:typeof fetch,softwareJpeg=false):Promise<void> {
  const time=Math.floor(now.getTime()/1000), token=crypto.randomUUID();
  const reservation=await db.prepare(`INSERT INTO gallery_masterpiece_job_state(id,next_at,lease_until,lease_token)
    VALUES(1,?1,?2,?3) ON CONFLICT(id) DO UPDATE SET next_at=excluded.next_at,lease_until=excluded.lease_until,
    lease_token=excluded.lease_token WHERE gallery_masterpiece_job_state.next_at<=?4
      AND gallery_masterpiece_job_state.lease_until<=?4`)
    .bind(time+60,time+100,token,time).run();
  if(!reservation.meta.changes)return;

  const state=await db.prepare('SELECT failures FROM gallery_masterpiece_job_state WHERE id=1 AND lease_token=?1')
    .bind(token).first<{failures:number}>();
  const priorFailures=state?.failures??0;
  let nextAt=time+60, result='idle', calls=0, failures=0;
  function retryAfter(seconds=0){
    failures=Math.min(priorFailures+1,7);
    const delay=Math.min(daySeconds,300*2**(failures-1));
    nextAt=time+Math.min(daySeconds,Math.max(delay,seconds)+parseInt(token.slice(0,4),16)%30);
  }
  const deadline=AbortSignal.timeout(55_000);
  const budgeted:typeof fetch=(input,init)=>{
    if(++calls>9)throw Error('Masterpieces request budget exhausted');
    const signal=init?.signal?AbortSignal.any([init.signal,deadline]):deadline;
    return fetcher(input,{...init,signal,redirect:'manual'});
  };
  try {
    await db.batch(VERIFIED_MASTERPIECE_SEEDS.map(({qid})=>db.prepare(
      'INSERT OR IGNORE INTO gallery_masterpiece_candidates(qid) VALUES(?1)').bind(qid)));
    const approved=await db.prepare(`SELECT i.image_key, w.qid, e.evidence_id, e.commons_pageid, e.revision_id,
      e.revision_sha1, e.file_timestamp, i.provider_object_id, e.source_url, i.image_url, i.artwork_json
      FROM gallery_masterwork_images i JOIN gallery_masterworks w ON w.canonical_id=i.canonical_id
      JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id
      LEFT JOIN gallery_masterpiece_image_checks q ON q.image_key=i.image_key
      WHERE i.provider='wikimedia' AND i.active=1 AND e.review_status='approved'
        AND e.revoked_at IS NULL AND e.valid_from<=?1 AND e.valid_until>?1
        AND coalesce(q.next_attempt,0)<=?1 AND coalesce(q.checked_at,0)<=?2
      ORDER BY e.valid_until, i.image_key LIMIT 1`)
      .bind(time,time-daySeconds).first<ApprovedImage>();
    const due=approved??await db.prepare(`SELECT qid FROM gallery_masterpiece_candidates WHERE next_attempt<=?1
      ORDER BY next_attempt,checked_at,qid LIMIT 1`).bind(time).first<{qid:string}>();
    if(!due||!qidPattern.test(due.qid))return;

    let latest:MasterpieceWikimediaCandidate|undefined;
    let reviewedFile:string|undefined;
    try {
      if(approved){
        const source=new URL(approved.source_url);
        const title=decodeURIComponent(source.pathname.replace(/^\/wiki\//u,'')).replace(/_/gu,' ');
        if(source.hostname!=='commons.wikimedia.org'||!title.startsWith('File:'))return;
        reviewedFile=title;
        latest=await readMasterpieceWikimedia(due.qid,title,{now,fetcher:budgeted});
      }else latest=(await fetchMasterpieceWikimedia([due.qid],{now,fetcher:budgeted}))[0];
    }catch(error) {
      const retry=(error as {retryAfter?:unknown;retryAfterSeconds?:unknown}|null);
      const seconds=retry?.retryAfterSeconds??retry?.retryAfter;
      retryAfter(typeof seconds==='number'&&Number.isFinite(seconds)?Math.ceil(seconds):0);
      result='upstream_retry';
      return;
    }
    if(!approved){
      await db.prepare(`INSERT INTO gallery_masterpiece_candidates(qid,observation_json,checked_at,next_attempt)
        VALUES(?1,?2,?3,?4) ON CONFLICT(qid) DO UPDATE SET observation_json=excluded.observation_json,
        checked_at=excluded.checked_at,next_attempt=excluded.next_attempt`)
        .bind(due.qid,latest?observation(latest):null,time,time+7*daySeconds).run();
      result=latest?'candidate_observed':'candidate_unavailable';
      if(latest)await recordPendingArtwork(db,latest,time);
      return;
    }
    const markImage=(checked:number|null,next:number)=>db.prepare(`INSERT INTO gallery_masterpiece_image_checks(image_key,checked_at,next_attempt)
      VALUES(?1,?2,?3) ON CONFLICT(image_key) DO UPDATE SET checked_at=excluded.checked_at,next_attempt=excluded.next_attempt`)
      .bind(approved.image_key,checked,next).run();
    await markImage(time,time+daySeconds);

    if(!latest||!sameEvidence(approved,latest)){
      await db.prepare(`UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=?2,
        updated_at=?2,review_reason='source_changed_or_unavailable'
        WHERE evidence_id=?1 AND review_status='approved' AND EXISTS (
          SELECT 1 FROM gallery_masterwork_images WHERE image_key=?3 AND current_evidence_id=?1)`)
        .bind(approved.evidence_id,time,approved.image_key).run();
      result='approval_revoked';
      return;
    }
    if(!reviewedFile||!thumbnailOnly(approved.image_url))return;
    const file=reviewedFile;
    const stored=JSON.parse(approved.artwork_json) as GalleryCandidate;
    const candidate=normalizeArtwork({
      ...stored,provider:'wikimedia',providerId:approved.provider_object_id,
      sourceUrl:approved.source_url,image:{url:approved.image_url},category:'fine-art',
    },wikimediaProvider);
    if(!candidate)return;
    const imageFetch:typeof fetch=async(input,init)=>{
      if(!thumbnailOnly(input))throw Error('Unapproved Wikimedia thumbnail redirect');
      const response=await budgeted(input,init);
      if(response.status===429||response.status===503){
        const declared=response.headers.get('Retry-After')??'';
        const seconds=/^\d+$/u.test(declared)?Number(declared):(Date.parse(declared)-now.getTime())/1000;
        await response.body?.cancel().catch(()=>{});
        throw new WikimediaBackoffError('commons',response.status,Number.isFinite(seconds)?Math.max(0,seconds):0,'http-backoff');
      }
      return response;
    };
    const asset=await materializeMasterpieceAsset(db,bucket,approved.image_key,candidate,wikimediaProvider,now,imageFetch,{
      softwareJpeg,
      loadSmallThumbnail:async()=>{
        await new Promise<void>(resolve=>setTimeout(resolve,WIKIMEDIA_MIN_INTERVAL_MS));
        return readMasterpieceThumbnailVariant(file,500,{now,fetcher:budgeted});
      },
    });
    result=asset?'approved_asset_ready':'approved_asset_unavailable';
    if(!asset)await markImage(null,time+3600);
  } catch (error) {
    result='job_retry';
    const seconds=(error as {retryAfter?:unknown}|null)?.retryAfter;
    retryAfter(typeof seconds==='number'&&Number.isFinite(seconds)?Math.ceil(seconds):0);
  } finally {
    await db.prepare(`UPDATE gallery_masterpiece_job_state SET next_at=?2,failures=?3,lease_until=0,lease_token=NULL
      WHERE id=1 AND lease_token=?1`).bind(token,nextAt,failures).run();
    console.info(JSON.stringify({event:'gallery_masterpieces_job',result,outbound:calls}));
  }
}

type Metrics=Pick<MasterpieceWikimediaCandidate,'pageviews'|'sitelinks'>;
function count(value:unknown):number|null {
  return typeof value==='number'&&Number.isSafeInteger(value)&&value>=0?value:null;
}

export async function updateMasterpieceScores(db:D1Database,now:Date):Promise<void> {
  const periodEnd=new Date(Date.UTC(now.getUTCFullYear(),now.getUTCMonth(),0));
  const periodStart=new Date(Date.UTC(periodEnd.getUTCFullYear(),periodEnd.getUTCMonth(),1));
  const ymd=(date:Date)=>date.toISOString().slice(0,10).replace(/-/gu,'');
  const start=ymd(periodStart),end=ymd(periodEnd);
  const {results}=await db.prepare(`SELECT qid,observation_json FROM gallery_masterpiece_candidates
    WHERE observation_json IS NOT NULL AND json_extract(observation_json,'$.pageviews.period.from')=?1
      AND json_extract(observation_json,'$.pageviews.period.to')=?2 ORDER BY qid LIMIT 500`)
    .bind(start,end).all<{qid:string;observation_json:string}>();
  const metrics=results.filter(row=>qidPattern.test(row.qid)).flatMap(row=>{
    try {
      const stored=JSON.parse(row.observation_json) as Metrics;
      return [{qid:row.qid, pageviews:{period:{from:start,to:end},en:count(stored.pageviews?.en),
        ja:count(stored.pageviews?.ja)},sitelinks:count(stored.sitelinks)}];
    } catch { return []; }
  });
  if(!metrics.length)return;
  const scores=scoreWikimediaCandidates(metrics),time=Math.floor(now.getTime()/1000);
  for(let offset=0;offset<metrics.length;offset+=20){
    await db.batch(metrics.slice(offset,offset+20).flatMap((row,index)=>{
      const {coverage,score}=scores[offset+index]!;
      return [
        db.prepare(`INSERT INTO gallery_masterpiece_scores(qid,period_start,period_end,en_views,ja_views,
          sitelinks,coverage,score,score_version,updated_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,'monthly-v1',?9)
          ON CONFLICT(qid,period_start) DO UPDATE SET en_views=excluded.en_views,ja_views=excluded.ja_views,
          sitelinks=excluded.sitelinks,coverage=excluded.coverage,score=excluded.score,updated_at=excluded.updated_at`)
          .bind(row.qid,start,end,row.pageviews.en,row.pageviews.ja,row.sitelinks,coverage,score,time),
        db.prepare('UPDATE gallery_masterworks SET score=?2 WHERE qid=?1').bind(row.qid,score??0),
      ];
    }));
  }
}
