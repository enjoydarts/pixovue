import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { isoSeconds } from '../types.ts';
import { cacheArtworkImage } from './assets.ts';
import { normalizeArtwork, type GalleryArtwork, type GalleryCandidate, type GalleryProvider } from './model.ts';

const sourceLifetime=180*86400;
const maxRestoresPerDay=24;

type WorkSource={image_id:string;candidate_json:string;next_attempt:number;failures:number};

export async function saveGalleryWork(db:D1Database,work:GalleryArtwork,candidate:GalleryCandidate,now:Date){
  const time=Math.floor(now.getTime()/1000);
  await db.batch([
    db.prepare(`INSERT INTO gallery_artworks(id,asset_id,json,saved_at) VALUES(?1,?2,?3,?4)
      ON CONFLICT(id) DO UPDATE SET asset_id=excluded.asset_id,json=excluded.json,saved_at=excluded.saved_at
      WHERE excluded.saved_at>=gallery_artworks.saved_at`)
      .bind(work.id,work.image.id,JSON.stringify(work),time),
    db.prepare(`INSERT INTO gallery_work_sources(id,image_id,candidate_json,saved_at) VALUES(?1,?2,?3,?4)
      ON CONFLICT(id) DO UPDATE SET image_id=excluded.image_id,candidate_json=excluded.candidate_json,
        saved_at=excluded.saved_at,next_attempt=0,failures=0,lease_token=NULL
      WHERE excluded.saved_at>=gallery_work_sources.saved_at`)
      .bind(work.id,work.image.id,JSON.stringify(candidate),time),
  ]);
}

export async function restoreGalleryWork(db:D1Database,bucket:R2Bucket,id:string,providers:GalleryProvider[],
                                         now:Date,fetcher:typeof fetch,softwareJpeg:boolean):Promise<GalleryArtwork|null>{
  const time=Math.floor(now.getTime()/1000);
  const stored=await db.prepare(`SELECT image_id,candidate_json,next_attempt,failures FROM gallery_work_sources
    WHERE id=?1 AND saved_at>?2`).bind(id,time-sourceLifetime).first<WorkSource>();
  if(!stored||stored.next_attempt>time)return null;
  let raw:GalleryCandidate;
  try{raw=JSON.parse(stored.candidate_json) as GalleryCandidate;}catch{return null;}
  const provider=providers.find(item=>item.id===raw?.provider);
  const candidate=provider&&normalizeArtwork(raw,provider);
  if(!provider||!candidate)return null;

  const lease=crypto.randomUUID();
  const locked=await db.prepare(`UPDATE gallery_work_sources SET next_attempt=?1,lease_token=?2
    WHERE id=?3 AND candidate_json=?4 AND image_id=?5 AND next_attempt<=?6`)
    .bind(time+60,lease,id,stored.candidate_json,stored.image_id,time).run();
  if(!locked.meta.changes)return null;

  const day=now.toISOString().slice(0,10);
  const budget=await db.prepare(`INSERT INTO gallery_restore_budget(day,attempts) VALUES(?1,1)
    ON CONFLICT(day) DO UPDATE SET attempts=attempts+1 WHERE attempts<?2`)
    .bind(day,maxRestoresPerDay).run();
  let image:Awaited<ReturnType<typeof cacheArtworkImage>>=null;
  if(budget.meta.changes){
    try{
      image=await cacheArtworkImage(db,bucket,provider,candidate,now,fetcher,{softwareJpeg,expectedId:stored.image_id});
    }catch{/* The reference remains available for a bounded retry. */}
  }
  if(!image){
    const failures=budget.meta.changes?Math.min(7,stored.failures+1):stored.failures;
    const delay=budget.meta.changes?Math.min(3600,30*2**failures):3600;
    await db.prepare('UPDATE gallery_work_sources SET next_attempt=?1,failures=?2,lease_token=NULL WHERE id=?3 AND lease_token=?4')
      .bind(time+delay,failures,id,lease).run();
    return null;
  }

  const work={...candidate,id,image,fetchedAt:isoSeconds(now)};
  const published=await db.batch([
    db.prepare(`INSERT INTO gallery_artworks(id,asset_id,json,saved_at)
      SELECT id,?1,?2,?3 FROM gallery_work_sources WHERE id=?4 AND lease_token=?5
      ON CONFLICT(id) DO UPDATE SET asset_id=excluded.asset_id,json=excluded.json,saved_at=excluded.saved_at`)
      .bind(image.id,JSON.stringify(work),time,id,lease),
    db.prepare('UPDATE gallery_work_sources SET saved_at=?1,next_attempt=0,failures=0,lease_token=NULL WHERE id=?2 AND lease_token=?3')
      .bind(time,id,lease),
  ]);
  return published[0]?.meta.changes?work:null;
}

export async function pruneGalleryWorkSources(db:D1Database,now:Date){
  const time=Math.floor(now.getTime()/1000);
  await db.batch([
    db.prepare(`DELETE FROM gallery_work_sources WHERE id IN
      (SELECT id FROM gallery_work_sources WHERE saved_at<=?1 ORDER BY saved_at LIMIT 320)`)
      .bind(time-sourceLifetime),
    db.prepare('DELETE FROM gallery_restore_budget WHERE day<?1')
      .bind(new Date(now.getTime()-40*86400_000).toISOString().slice(0,10)),
  ]);
}
