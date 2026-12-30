import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { downloadGalleryImage, galleryJpegSize, maxGalleryBytes } from './assets.ts';
import { isSafeMasterpieceThumbnailUrl } from './masterpieces-wikimedia.ts';
import { galleryDescription, galleryThemes, galleryText, galleryUrl, openRights, sha256Hex,
  type GalleryArtwork, type GalleryCandidate, type GalleryProvider } from './model.ts';

const assetLifetime = 14 * 86400;
const masterpieceAssetKeyPattern = /^gallery\/masterpieces\/v1\/[0-9a-f]{64}\/(?:[a-f0-9-]{36}\.jpg|imported\.jpg)$/u;
const digestPattern = /^[0-9a-f]{64}$/u;

export type MasterpieceWork = {
  artwork: GalleryArtwork;
  canonicalId: string;
  validUntil: number;
  score: number;
};
export type MasterpieceImage = { id: string; width: number; height: number; size: number; expiresAt: number };

type EligibleRow = {
  image_key: string; canonical_id: string; score: number; valid_until: number; artwork_json: string;
  artwork_id: string | null; revision_id: string | number | null; asset_id: string; width: number; height: number; size: number;
};
type MaterialRow = {
  image_key: string; canonical_id: string; provider: string; provider_object_id: string;
  image_url: string; source_url: string; current_evidence_id: string; valid_until: number;
  commons_pageid: number | string | null; revision_sha1: string | null; file_timestamp: string | null;
};
type SmallThumbnail = {
  thumbnail: { url: string; requestedWidth: number };
  commonsPageId: number;
  sha1: string | null;
  fileTimestamp: string | null;
};
type MaterialOptions = { softwareJpeg?: boolean; loadSmallThumbnail?: () => Promise<SmallThumbnail | null> };

function eligibleSql(extra: string) {
  return `SELECT i.image_key,m.canonical_id,m.score,
      MIN(e.valid_until,COALESCE(legacy_asset.expires_at,master_asset.expires_at)) AS valid_until,
      COALESCE(legacy.json,i.artwork_json) AS artwork_json,
      legacy.id AS artwork_id,e.revision_id,COALESCE(legacy_asset.id,master_asset.id) AS asset_id,
      COALESCE(legacy_asset.width,master_asset.width) AS width,
      COALESCE(legacy_asset.height,master_asset.height) AS height,
      COALESCE(legacy_asset.size,master_asset.size) AS size
    FROM gallery_masterwork_images i
    JOIN gallery_masterworks m ON m.canonical_id=i.canonical_id AND m.state='active'
    JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id AND e.image_key=i.image_key
      AND e.provider=i.provider AND e.provider_object_id=i.provider_object_id AND e.source_url=i.source_url
    LEFT JOIN gallery_artworks legacy ON legacy.id=i.legacy_artwork_id
    LEFT JOIN gallery_assets legacy_asset ON legacy_asset.id=legacy.asset_id AND legacy_asset.expires_at>?1
    LEFT JOIN gallery_masterpiece_image_assets image_asset ON image_asset.image_key=i.image_key
      AND image_asset.evidence_id=e.evidence_id
    LEFT JOIN gallery_masterpiece_assets master_asset ON master_asset.id=image_asset.asset_id AND master_asset.expires_at>?1
    WHERE i.active=1 AND e.review_status='approved' AND e.reviewed_at IS NOT NULL
      AND e.reviewer IS NOT NULL AND length(trim(e.reviewer))>0 AND e.policy_version IS NOT NULL
      AND e.valid_from IS NOT NULL AND e.valid_from<=?1 AND e.valid_until>?1 AND e.revoked_at IS NULL
      AND e.reviewed_at BETWEEN ?1-1209600 AND ?1 AND e.valid_until<=e.reviewed_at+1209600
      AND (i.provider<>'wikimedia' OR (e.commons_pageid IS NOT NULL AND e.revision_id IS NOT NULL
        AND e.revision_sha1 IS NOT NULL AND length(e.revision_sha1)>0 AND e.file_timestamp IS NOT NULL
        AND e.license_label IS NOT NULL AND e.source_url LIKE 'https://commons.wikimedia.org/%'))
      AND (legacy_asset.id IS NOT NULL OR master_asset.id IS NOT NULL) ${extra}
    ORDER BY m.canonical_id, i.priority DESC, (legacy_asset.id IS NOT NULL) DESC, i.image_key LIMIT 192`;
}

async function rows(db: D1Database, now: Date, extra = '', values: unknown[] = []): Promise<EligibleRow[]> {
  const result = await db.prepare(eligibleSql(extra)).bind(Math.floor(now.getTime() / 1000), ...values)
    .all<EligibleRow>();
  return result.results;
}

function materializeRow(row: EligibleRow): MasterpieceWork | null {
  let raw: unknown;
  try { raw = JSON.parse(row.artwork_json) as unknown; } catch { return null; }
  if (!raw || typeof raw !== 'object' || Array.isArray(raw)) return null;
  const value = raw as Partial<GalleryArtwork>;
  const title = galleryText(value.title, 116), titleJa = galleryText(value.titleJa, 116);
  const sourceUrl = galleryUrl(value.sourceUrl)?.href;
  if (!/^[0-9a-f]{64}$/u.test(value.id ?? '') || !title || !sourceUrl ||
      typeof value.provider !== 'string' || !/^[a-z0-9-]{1,32}$/u.test(value.provider) ||
      typeof value.providerId !== 'string' || !/^[A-Za-z0-9._/:\-]{1,160}$/u.test(value.providerId) ||
      !galleryThemes.includes(value.category as (typeof galleryThemes)[number]) || !digestPattern.test(row.asset_id) ||
      !Number.isInteger(row.width) || row.width < 64 || row.width > 1280 ||
      !Number.isInteger(row.height) || row.height < 64 || row.height > 800 ||
      !Number.isInteger(row.size) || row.size < 16 || row.size > maxGalleryBytes) return null;
  const revision = String(row.revision_id ?? '');
  const detailsUrl = value.provider === 'wikimedia' && /^[1-9][0-9]{0,15}$/u.test(revision)
    ? `https://commons.wikimedia.org/w/index.php?oldid=${revision}` : sourceUrl;
  const artwork: GalleryArtwork = {
    id: row.artwork_id ?? value.id!, provider: value.provider, providerId: value.providerId,
    title, titleJa: titleJa || undefined, creator: galleryText(value.creator, 90) || undefined,
    creatorJa: galleryText(value.creatorJa, 90) || undefined,
    creationDate: galleryText(value.creationDate, 48) || undefined,
    creationDateStart: Number.isInteger(value.creationDateStart) ? value.creationDateStart : undefined,
    creationDateEnd: Number.isInteger(value.creationDateEnd) ? value.creationDateEnd : undefined,
    description: galleryDescription(value.description, 500), descriptionJa: galleryDescription(value.descriptionJa, 500),
    institution: galleryText(value.institution, 96) || undefined, country: galleryText(value.country, 60) || undefined,
    category: value.category as GalleryArtwork['category'], tags: Array.isArray(value.tags)
      ? value.tags.slice(0, 8).map(tag => galleryText(tag, 35)).filter(Boolean) : undefined,
    rights: openRights(value.rights), metadataRights: galleryText(value.metadataRights, 110) || undefined,
    sourceUrl: detailsUrl, image: { id: row.asset_id, width: row.width, height: row.height },
    fetchedAt: typeof value.fetchedAt === 'string' ? galleryText(value.fetchedAt, 24) : '',
    descriptionAi: value.descriptionAi === true,
  };
  return {
    canonicalId: row.canonical_id,
    validUntil: row.valid_until,
    score: Number.isFinite(row.score) ? row.score : 0,
    artwork: { ...artwork, ...(row.artwork_id ? { id: row.artwork_id } : {}),
      image: { id: row.asset_id, width: row.width, height: row.height } },
  };
}

export async function listMasterpieceWorks(db: D1Database, now: Date): Promise<MasterpieceWork[]> {
  const result: MasterpieceWork[] = [];
  for (const row of (await rows(db, now)).slice(0, 192)) {
    const work = materializeRow(row);
    if (!work) continue;
    result.push(work);
  }
  return result;
}

export async function getMasterpieceWork(db: D1Database, id: string, now: Date): Promise<MasterpieceWork | null> {
  if (!/^(?:wikidata:Q[1-9][0-9]*|[0-9a-f]{64})$/u.test(id)) return null;
  const found = await db.prepare(eligibleSql(`AND (m.canonical_id=?2 OR i.legacy_artwork_id=?2 OR
      json_extract(i.artwork_json,'$.id')=?2 OR json_extract(legacy.json,'$.id')=?2)`))
    .bind(Math.floor(now.getTime() / 1000), id).first<EligibleRow>();
  return found ? materializeRow(found) : null;
}

async function materializable(db: D1Database, imageKey: string, now: Date): Promise<MaterialRow | null> {
  return db.prepare(`SELECT i.image_key,i.canonical_id,i.provider,i.provider_object_id,i.image_url,i.source_url,
      e.evidence_id AS current_evidence_id,e.valid_until,e.commons_pageid,e.revision_sha1,e.file_timestamp
    FROM gallery_masterwork_images i JOIN gallery_masterworks m ON m.canonical_id=i.canonical_id AND m.state='active'
    JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id AND e.image_key=i.image_key
    WHERE i.image_key=?1 AND i.active=1 AND i.legacy_artwork_id IS NULL
      AND e.provider=i.provider AND e.provider_object_id=i.provider_object_id AND e.source_url=i.source_url
      AND e.review_status='approved' AND e.reviewed_at IS NOT NULL AND e.reviewer IS NOT NULL
      AND length(trim(e.reviewer))>0 AND e.policy_version IS NOT NULL AND e.valid_from<=?2
      AND e.valid_until>?2 AND e.revoked_at IS NULL AND e.reviewed_at BETWEEN ?2-1209600 AND ?2
      AND e.valid_until<=e.reviewed_at+1209600
      AND (i.provider<>'wikimedia' OR (e.commons_pageid IS NOT NULL AND e.revision_id IS NOT NULL
        AND e.revision_sha1 IS NOT NULL AND length(e.revision_sha1)>0 AND e.file_timestamp IS NOT NULL
        AND e.license_label IS NOT NULL AND e.source_url LIKE 'https://commons.wikimedia.org/%'))`)
    .bind(imageKey, Math.floor(now.getTime() / 1000)).first<MaterialRow>();
}

const canLinkAsset = `EXISTS(SELECT 1 FROM gallery_masterwork_images i
          JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id
          WHERE i.image_key=?1 AND i.current_evidence_id=?3 AND i.active=1
            AND e.provider=i.provider AND e.provider_object_id=i.provider_object_id AND e.source_url=i.source_url
            AND e.review_status='approved' AND e.valid_from<=?4 AND e.valid_until>?4 AND e.revoked_at IS NULL
            AND e.reviewed_at BETWEEN ?4-1209600 AND ?4 AND e.valid_until<=e.reviewed_at+1209600)`;

export async function materializeMasterpieceAsset(
  db: D1Database, bucket: R2Bucket, imageKey: string, candidate: GalleryCandidate,
  provider: GalleryProvider, now: Date, fetcher: typeof fetch, options: MaterialOptions = {},
): Promise<MasterpieceImage | null> {
  const time = Math.floor(now.getTime() / 1000);
  const row = await materializable(db, imageKey, now);
  if (!row || candidate.provider !== row.provider || provider.id !== row.provider ||
      candidate.providerId !== row.provider_object_id || candidate.image.url !== row.image_url ||
      candidate.sourceUrl !== row.source_url) return null;
  function download(url: string) {
    const safeFetcher: typeof fetch = (input, init) => {
      if (row?.provider === 'wikimedia') {
        const address = input instanceof Request ? input.url : input.toString();
        if (!isApprovedWikimediaThumbnail(input, provider.imageHosts) ||
            new URL(address).pathname !== new URL(url).pathname)
          return Promise.reject(new Error('Unapproved Wikimedia thumbnail URL'));
      }
      return fetcher(input, init);
    };
    return downloadGalleryImage(url, provider.imageHosts, safeFetcher, options.softwareJpeg === true);
  }
  let downloaded = await download(candidate.image.url);
  if (!downloaded && row.provider === 'wikimedia' && options.loadSmallThumbnail) {
    const primaryPath = new URL(row.image_url).pathname;
    if (/\/960px-[^/]+$/u.test(primaryPath)) {
      const small = await options.loadSmallThumbnail();
      const expectedPath = primaryPath.replace(/\/960px-([^/]+)$/u, '/500px-$1');
      if (small?.thumbnail.requestedWidth === 500 && row.revision_sha1 && small.sha1 === row.revision_sha1 &&
          String(small.commonsPageId) === String(row.commons_pageid) &&
          Date.parse(small.fileTimestamp ?? '') === Date.parse(row.file_timestamp ?? '') &&
          isApprovedWikimediaThumbnail(small.thumbnail.url, provider.imageHosts) &&
          new URL(small.thumbnail.url).pathname === expectedPath) {
        downloaded = await download(small.thumbnail.url);
      }
    }
  }
  if (!downloaded) return null;
  const dimensions = galleryJpegSize(downloaded.bytes);
  if (!dimensions || dimensions.width !== downloaded.width || dimensions.height !== downloaded.height) return null;
  const id = await sha256Hex(downloaded.bytes);
  const currentEvidence = await materializable(db, imageKey, now);
  if (!currentEvidence || currentEvidence.current_evidence_id !== row.current_evidence_id ||
      currentEvidence.image_url !== row.image_url || currentEvidence.source_url !== row.source_url) return null;
  const expiresAt = Math.min(time + assetLifetime, currentEvidence.valid_until);
  if (expiresAt <= time) return null;
  const existing = await db.prepare(`SELECT id,object_key,width,height,size,expires_at
    FROM gallery_masterpiece_assets WHERE id=?1`).bind(id).first<{
      id: string; object_key: string; width: number; height: number; size: number; expires_at: number;
    }>();
  const cached = existing && existing.expires_at > time && masterpieceAssetKeyPattern.test(existing.object_key)
    ? await bucket.head(existing.object_key) : null;
  if (existing && cached?.size === existing.size && cached.size === downloaded.bytes.length &&
      cached.customMetadata?.hash === id && cached.httpMetadata?.contentType === 'image/jpeg') {
    await db.batch([
      db.prepare('UPDATE gallery_masterpiece_assets SET expires_at=MAX(expires_at,?1) WHERE id=?2')
        .bind(expiresAt, id),
      db.prepare(`INSERT OR IGNORE INTO gallery_masterpiece_image_assets(image_key,asset_id,evidence_id)
        SELECT ?1,?2,?3 WHERE ${canLinkAsset}`)
        .bind(imageKey, id, row.current_evidence_id, time),
    ]);
    const linked = await db.prepare('SELECT 1 AS ok FROM gallery_masterpiece_image_assets WHERE image_key=?1 AND asset_id=?2 AND evidence_id=?3')
      .bind(imageKey, id, row.current_evidence_id).first<{ ok: number }>();
    return linked ? { id, width: existing.width, height: existing.height, size: existing.size, expiresAt } : null;
  }
  const objectKey = `gallery/masterpieces/v1/${id}/${crypto.randomUUID()}.jpg`;
  await bucket.put(objectKey, downloaded.bytes, {
    httpMetadata: { contentType: 'image/jpeg' },
    customMetadata: { hash: id, width: String(downloaded.width), height: String(downloaded.height) },
  });
  try {
    await db.batch([
      db.prepare(`INSERT INTO gallery_masterpiece_assets(id,object_key,width,height,size,expires_at)
        SELECT ?2,?5,?6,?7,?8,?9 WHERE ${canLinkAsset}
        ON CONFLICT(id) DO UPDATE SET object_key=excluded.object_key,
          width=excluded.width,height=excluded.height,size=excluded.size,expires_at=MAX(expires_at,excluded.expires_at)`)
        .bind(imageKey, id, row.current_evidence_id, time, objectKey,
          downloaded.width, downloaded.height, downloaded.bytes.length, expiresAt),
      db.prepare(`INSERT OR IGNORE INTO gallery_masterpiece_image_assets(image_key,asset_id,evidence_id)
        SELECT ?1,?2,?3 WHERE ${canLinkAsset}`)
        .bind(imageKey, id, row.current_evidence_id, time),
    ]);
    const linked = await db.prepare(`SELECT 1 AS ok FROM gallery_masterpiece_image_assets
      WHERE image_key=?1 AND asset_id=?2 AND evidence_id=?3`).bind(imageKey, id, row.current_evidence_id).first<{ ok: number }>();
    if (!linked) { await bucket.delete(objectKey); return null; }
  } catch (error) {
    await bucket.delete(objectKey).catch(() => {});
    throw error;
  }
  return { id, width: downloaded.width, height: downloaded.height, size: downloaded.bytes.length, expiresAt };
}

export async function masterpieceImageResponse(
  request: Request, db: D1Database, bucket: R2Bucket, id: string, now: Date,
): Promise<Response | null> {
  if (!digestPattern.test(id)) return null;
  const time = Math.floor(now.getTime() / 1000);
  const row = await db.prepare(`SELECT a.id,a.object_key,a.width,a.height,a.size,
      MIN(a.expires_at,e.valid_until) AS expires_at
    FROM gallery_masterpiece_assets a
    JOIN gallery_masterpiece_image_assets ia ON ia.asset_id=a.id
    JOIN gallery_masterwork_images i ON i.image_key=ia.image_key AND i.active=1
    JOIN gallery_masterworks m ON m.canonical_id=i.canonical_id AND m.state='active'
    JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id AND e.image_key=i.image_key
      AND ia.evidence_id=e.evidence_id AND e.provider=i.provider
      AND e.provider_object_id=i.provider_object_id AND e.source_url=i.source_url
    WHERE a.id=?1 AND a.expires_at>?2 AND e.review_status='approved' AND e.reviewed_at IS NOT NULL
      AND e.reviewer IS NOT NULL AND length(trim(e.reviewer))>0 AND e.policy_version IS NOT NULL
      AND e.valid_from<=?2 AND e.valid_until>?2 AND e.revoked_at IS NULL
      AND e.reviewed_at BETWEEN ?2-1209600 AND ?2 AND e.valid_until<=e.reviewed_at+1209600
      AND (i.provider<>'wikimedia' OR (e.commons_pageid IS NOT NULL AND e.revision_id IS NOT NULL
        AND e.revision_sha1 IS NOT NULL AND length(e.revision_sha1)>0 AND e.file_timestamp IS NOT NULL
        AND e.license_label IS NOT NULL AND e.source_url LIKE 'https://commons.wikimedia.org/%'))
    ORDER BY e.valid_until DESC LIMIT 1`).bind(id, time).first<{
      id: string; object_key: string; width: number; height: number; size: number; expires_at: number;
    }>();
  if (!row || !masterpieceAssetKeyPattern.test(row.object_key) || row.size < 16 || row.size > maxGalleryBytes ||
      row.width < 64 || row.width > 1280 || row.height < 64 || row.height > 800) return null;
  const ttl = Math.min(3600, row.expires_at - time);
  if (ttl <= 0) return null;
  const headers = {
    'Cache-Control': `private, max-age=${ttl}, no-transform`,
    'Vary': 'Authorization', 'X-Content-Type-Options': 'nosniff', 'ETag': `"${id}"`,
  };
  if (request.headers.get('If-None-Match') === headers.ETag) return new Response(null, { status: 304, headers });
  const file = await bucket.get(row.object_key);
  if (!file || file.size !== row.size || file.size > maxGalleryBytes || file.httpMetadata?.contentType !== 'image/jpeg') return null;
  const imported = row.object_key === `gallery/masterpieces/v1/${id}/imported.jpg`;
  if (!imported && file.customMetadata?.hash !== id) return null;
  let body: Uint8Array<ArrayBuffer>;
  if (imported) {
    if (!file.body) return null;
    const reader = file.body.getReader();
    const chunks: Uint8Array[] = [];
    let size = 0;
    try {
      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        size += value.byteLength;
        if (size > maxGalleryBytes || size > row.size) {
          await reader.cancel().catch(() => {});
          return null;
        }
        chunks.push(value);
      }
    } finally { reader.releaseLock(); }
    body = new Uint8Array(size);
    let offset = 0;
    for (const chunk of chunks) { body.set(chunk, offset); offset += chunk.byteLength; }
    if (body.byteLength !== row.size || await sha256Hex(body) !== id) return null;
  } else {
    return new Response(file.body as unknown as ReadableStream, {
      headers: { ...headers, 'Content-Type': 'image/jpeg', 'Content-Length': String(file.size) },
    });
  }
  return new Response(body, {
    headers: { ...headers, 'Content-Type': 'image/jpeg', 'Content-Length': String(file.size) },
  });
}

export async function pruneMasterpieceAssets(db: D1Database, bucket: R2Bucket, now: Date): Promise<void> {
  const time = Math.floor(now.getTime() / 1000);
  const expiredAsset = `(a.expires_at<=?1 OR NOT EXISTS(
      SELECT 1 FROM gallery_masterpiece_image_assets ia
      JOIN gallery_masterwork_images i ON i.image_key=ia.image_key AND i.active=1
      JOIN gallery_masterworks m ON m.canonical_id=i.canonical_id AND m.state='active'
      JOIN gallery_rights_evidence e ON e.evidence_id=i.current_evidence_id AND e.image_key=i.image_key
        AND ia.evidence_id=e.evidence_id AND e.provider=i.provider
        AND e.provider_object_id=i.provider_object_id AND e.source_url=i.source_url
      WHERE ia.asset_id=a.id AND e.review_status='approved' AND e.valid_from<=?1
        AND e.valid_until>?1 AND e.revoked_at IS NULL AND e.reviewed_at BETWEEN ?1-1209600 AND ?1
        AND e.valid_until<=e.reviewed_at+1209600))`;
  const expired = await db.prepare(`SELECT a.id,a.object_key FROM gallery_masterpiece_assets a
    WHERE ${expiredAsset} ORDER BY a.expires_at LIMIT 128`)
    .bind(time).all<{ id: string; object_key: string }>();
  for (const row of expired.results) {
    const removed = await db.prepare(`DELETE FROM gallery_masterpiece_assets AS a
      WHERE a.id=?2 AND a.object_key=?3 AND ${expiredAsset}`)
      .bind(time, row.id, row.object_key).run();
    if (removed.meta.changes && masterpieceAssetKeyPattern.test(row.object_key))
      await bucket.delete(row.object_key);
  }
}

export function isApprovedWikimediaThumbnail(value: RequestInfo | URL | unknown, hosts: readonly string[]): boolean {
  let input: string;
  if (typeof value === 'string') input = value;
  else if (value instanceof URL) input = value.href;
  else if (value instanceof Request) input = value.url;
  else return false;
  const url = galleryUrl(input, hosts);
  return Boolean(url && isSafeMasterpieceThumbnailUrl(url.href));
}
