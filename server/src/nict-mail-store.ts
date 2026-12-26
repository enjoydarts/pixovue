import type { D1Database } from '@cloudflare/workers-types';
import type { NictReportSnapshot } from './nict-public-sources.ts';

/** A single compact row is retained for the latest NICT daily mail. */
export const NICT_DAILY_REPORT_CACHE_KEY = 'space-weather:nict-daily-report';
export const NICT_DAILY_REPORT_RETENTION_SECONDS = 30 * 24 * 60 * 60;

export interface NictDailyMailReceipt {
  category: string;
  issuedAt: number | null;
  receivedAt: number;
  label?: string;
}

const DEFAULT_LABEL = 'NICT 日報';
const MAX_LABEL_LENGTH = 120;

function validEpoch(value: unknown): value is number {
  return typeof value === 'number' && Number.isSafeInteger(value) && value > 0;
}

function normalizeReceipt(value: unknown): NictReportSnapshot | null {
  if (!value || typeof value !== 'object' || Array.isArray(value)) return null;
  const receipt = value as Partial<NictDailyMailReceipt>;
  if (receipt.category !== 'daily' || !validEpoch(receipt.issuedAt) || !validEpoch(receipt.receivedAt)
    || receipt.receivedAt < receipt.issuedAt) return null;
  const label = typeof receipt.label === 'string' && receipt.label.trim().length > 0
    && receipt.label.length <= MAX_LABEL_LENGTH && !/[\u0000-\u001f\u007f]/.test(receipt.label)
    ? receipt.label.trim() : DEFAULT_LABEL;
  return { label, category: 'daily', issuedAt: receipt.issuedAt, receivedAt: receipt.receivedAt };
}

/**
 * Store validated, already-decoded daily-mail metadata only. The conditional
 * UPSERT makes retries idempotent and prevents an older delivery from
 * replacing a newer issued report. No address, headers, or message body is
 * accepted or persisted.
 */
export async function saveNictDailyReport(db: D1Database, receipt: NictDailyMailReceipt): Promise<boolean> {
  const report = normalizeReceipt(receipt);
  if (!report || report.issuedAt === null) return false;
  const expiresAt = report.receivedAt + NICT_DAILY_REPORT_RETENTION_SECONDS;
  const result = await db.prepare(`INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token)
    VALUES(?1,?2,?3,0,NULL)
    ON CONFLICT(scene) DO UPDATE SET json=excluded.json,expires_at=excluded.expires_at,lease_until=0,lease_token=NULL
    WHERE COALESCE(CASE WHEN json_valid(scene_cache.json) THEN CAST(json_extract(scene_cache.json,'$.issuedAt') AS INTEGER) END,0)<?4`)
    .bind(NICT_DAILY_REPORT_CACHE_KEY, JSON.stringify(report), expiresAt, report.issuedAt).run();
  return (result.meta?.changes ?? 0) > 0;
}

/** Return the current report when retained and structurally valid. */
export async function readNictDailyReport(db: D1Database, now: number): Promise<NictReportSnapshot | null> {
  if (!validEpoch(now)) return null;
  const row = await db.prepare('SELECT json,expires_at FROM scene_cache WHERE scene=?1')
    .bind(NICT_DAILY_REPORT_CACHE_KEY).first<{ json: string | null; expires_at: number }>();
  if (!row?.json || !Number.isSafeInteger(row.expires_at) || row.expires_at <= now) return null;
  try {
    const report = normalizeReceipt(JSON.parse(row.json));
    if (!report || report.issuedAt === null || report.receivedAt > now + 60
      || row.expires_at !== report.receivedAt + NICT_DAILY_REPORT_RETENTION_SECONDS) return null;
    return report;
  } catch {
    return null;
  }
}
