import type { D1Database } from '@cloudflare/workers-types';
/** No ticket or provider credential is stored. Permit one start per device interval. */
export async function reserveSocket(db:D1Database,hash:string,now:number):Promise<boolean> {
  if(!/^[a-f0-9]{64}$/.test(hash)||!Number.isSafeInteger(now))return false;
  const r=await db.prepare(`INSERT INTO dmdata_socket_rate(device_hash,next_at) VALUES(?1,?2)
    ON CONFLICT(device_hash) DO UPDATE SET next_at=excluded.next_at WHERE dmdata_socket_rate.next_at<=?3`)
    .bind(hash,now+20,now).run();return r.meta.changes===1;
}
