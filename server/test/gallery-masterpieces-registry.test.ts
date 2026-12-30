import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync } from 'node:fs';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { galleryFixture, galleryFixtureImage } from '../src/gallery/fixture.ts';
import { galleryImageResponse } from '../src/gallery/assets.ts';
import { getMasterpieceWork, listMasterpieceWorks, materializeMasterpieceAsset, masterpieceImageResponse, pruneMasterpieceAssets } from '../src/gallery/masterpieces-registry.ts';
import { sha256Hex, type GalleryCandidate, type GalleryProvider } from '../src/gallery/model.ts';

const now = new Date('2026-12-28T12:00:00Z');
const time = Math.floor(now.getTime() / 1000);

function storage() {
  const sqlite = new DatabaseSync(':memory:');
  for (const migration of ['0017_scene_scoped_cache.sql', '0018_gallery.sql', '0019_gallery_work_sources.sql', '0024_gallery_masterpieces.sql'])
    sqlite.exec(readFileSync(new URL('../migrations/' + migration, import.meta.url), 'utf8'));
  const db = {
    prepare(sql: string) {
      return { bind(...args: SQLInputValue[]) {
        const statement = sqlite.prepare(sql);
        return {
          first: async () => statement.get(...args) ?? null,
          all: async () => ({ results: statement.all(...args) }),
          run: async () => ({ meta: { changes: Number(statement.run(...args).changes) } }),
        };
      } };
    },
    batch: async (statements: Array<{ run: () => Promise<unknown> }>) => Promise.all(statements.map(statement => statement.run())),
  } as unknown as D1Database;
  const objects = new Map<string, { size: number; bytes: Uint8Array<ArrayBuffer>; httpMetadata?: { contentType: string }; customMetadata?: Record<string, string> }>();
  const bucket = {
    head: async (key: string) => objects.get(key) ?? null,
    get: async (key: string) => { const entry = objects.get(key); return entry ? { ...entry, body: new Response(entry.bytes).body } : null; },
    put: async (key: string, bytes: Uint8Array<ArrayBuffer>, options: { httpMetadata: { contentType: string }; customMetadata: Record<string, string> }) => {
      objects.set(key, { ...options, size: bytes.length, bytes });
    },
    delete: async (keys: string | string[]) => { for (const key of [keys].flat()) objects.delete(key); },
  } as unknown as R2Bucket;
  return { db, sqlite, bucket, objects };
}

function seed(sqlite: DatabaseSync, key: string, qid: string, providerId: string, status: string, until = time + 3600, legacyId: string | null = null) {
  const canonical = `wikidata:${qid}`;
  const artworkId = (qid === 'Q100' ? 'a' : qid === 'Q101' ? 'b' : 'c').repeat(64);
  const artwork = {
    id: artworkId, provider: legacyId ? 'met' : 'wikimedia', providerId,
    title: `Work ${qid}`, category: 'fine-art', sourceUrl: 'https://commons.wikimedia.org/wiki/File:Test.jpg',
    image: { id: '0'.repeat(64), width: 100, height: 100 },
  };
  sqlite.prepare(`INSERT INTO gallery_masterworks(canonical_id,qid,score,work_json,state,created_at,updated_at)
    VALUES(?,?,0.8,'{}','active',?,?)`).run(canonical, qid, time, time);
  sqlite.prepare(`INSERT INTO gallery_masterwork_images(image_key,canonical_id,provider,provider_object_id,profile,
    source_url,image_url,legacy_artwork_id,artwork_json,priority,active,created_at,updated_at)
    VALUES(?,?,?,?,?,'https://commons.wikimedia.org/wiki/File:Test.jpg',
      'https://thumb.wikimedia.org/wikipedia/commons/thumb/a/ab/File.jpg/960px-File.jpg',?,?,1,1,?,?)`)
    .run(key, canonical, artwork.provider, providerId, 'd1001-960', legacyId, JSON.stringify(artwork), time, time);
  const evidence = `evidence-${key}`;
  sqlite.prepare(`INSERT INTO gallery_rights_evidence(evidence_id,image_key,provider,provider_object_id,
    commons_pageid,revision_id,revision_sha1,file_timestamp,license_label,source_url,
    review_status,reviewer,policy_version,review_reason,reviewed_at,valid_from,valid_until,created_at,updated_at)
    VALUES(?,?,?,?, '12','34','abcdef0123456789','2026-12-28T11:59:00Z','Public domain',?,
      ?,'reviewer-1','policy-1','reviewed',?,?,?, ?,?)`)
    .run(evidence, key, artwork.provider, providerId, artwork.sourceUrl, status, time - 60, time - 60, until, time - 60, time - 60);
  sqlite.prepare('UPDATE gallery_masterwork_images SET current_evidence_id=? WHERE image_key=?').run(evidence, key);
  if (legacyId) {
    sqlite.prepare('INSERT INTO gallery_assets(id,object_key,width,height,size,expires_at) VALUES(?,?,?,?,?,?)')
      .run('c'.repeat(64), 'gallery/v1/' + 'c'.repeat(64) + '/legacy.jpg', 200, 100, 128, time + 3600);
    sqlite.prepare('INSERT INTO gallery_artworks(id,asset_id,json,saved_at) VALUES(?,?,?,?)')
      .run(legacyId, 'c'.repeat(64), JSON.stringify({ ...artwork, id: legacyId, provider: 'met', image: { id: 'c'.repeat(64), width: 200, height: 100 } }), time);
  }
  return { canonical, evidence, artworkId };
}

const provider: GalleryProvider = { id: 'wikimedia', imageHosts: ['thumb.wikimedia.org', 'upload.wikimedia.org'], search: async () => [] };
function candidate(providerId: string): GalleryCandidate {
  return {
    provider: 'wikimedia', providerId, title: 'Curated masterpiece', category: 'fine-art',
    image: { url: 'https://thumb.wikimedia.org/wikipedia/commons/thumb/a/ab/File.jpg/960px-File.jpg' },
    sourceUrl: 'https://commons.wikimedia.org/wiki/File:Test.jpg',
  };
}

test('rights gate hides pending, revoked and expired evidence while approved museum aliases remain', async () => {
  const { db, sqlite } = storage();
  seed(sqlite, 'pending', 'Q100', 'commons-pending', 'pending');
  const expired = seed(sqlite, 'expired', 'Q101', 'commons-expired', 'approved', time);
  seed(sqlite, 'museum', 'Q102', 'museum-object-1', 'approved', time + 3600, 'd'.repeat(64));
  assert.deepEqual((await listMasterpieceWorks(db, now)).map(row => row.canonicalId), ['wikidata:Q102']);
  assert.equal(await getMasterpieceWork(db, expired.canonical, now), null);
  sqlite.prepare("UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=? WHERE evidence_id=?")
    .run(time, expired.evidence);
  assert.equal(await getMasterpieceWork(db, expired.artworkId, now), null);
});

test('same bytes share only the separate masterpiece asset, and a surviving approved source keeps it deliverable', async () => {
  const { db, sqlite, bucket } = storage();
  const first = seed(sqlite, 'commons-image', 'Q100', 'commons-object-1', 'approved');
  const second = seed(sqlite, 'museum-image', 'Q101', 'commons-object-2', 'approved');
  const fixtureArtwork = galleryFixture(now).payload!.artworks[0]!;
  const bytes = new Uint8Array(await galleryFixtureImage(fixtureArtwork.image.id)!.arrayBuffer());
  const fetcher: typeof fetch = async () => new Response(bytes, { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(bytes.length) } });
  const a = await materializeMasterpieceAsset(db, bucket, 'commons-image', candidate('commons-object-1'), provider, now, fetcher);
  const b = await materializeMasterpieceAsset(db, bucket, 'museum-image', candidate('commons-object-2'), provider, now, fetcher);
  assert.ok(a && b);
  assert.equal(a.id, b.id);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_masterpiece_assets').get()?.n, 1);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_masterpiece_image_assets').get()?.n, 2);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_assets').get()?.n, 0);
  const museumKey = `gallery/v1/${a.id}/${crypto.randomUUID()}.jpg`;
  await bucket.put(museumKey, bytes, { httpMetadata: { contentType: 'image/jpeg' }, customMetadata: { hash: a.id } });
  sqlite.prepare('INSERT INTO gallery_assets(id,object_key,width,height,size,expires_at) VALUES(?,?,?,?,?,?)')
    .run(a.id, museumKey, 400, 250, bytes.length, time + 3600);
  const response = await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg', { headers: { 'If-None-Match': `"${a.id}"` } }), db, bucket, a.id, now);
  assert.equal(response?.status, 304);
  assert.match(response?.headers.get('Cache-Control') ?? '', /max-age=3600/u);
  sqlite.prepare("UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=? WHERE evidence_id=?")
    .run(time, first.evidence);
  assert.equal((await listMasterpieceWorks(db, now)).map(row => row.canonicalId).join(','), 'wikidata:Q101');
  assert.equal((await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, a.id, now))?.status, 200);
  sqlite.prepare("UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=? WHERE evidence_id=?")
    .run(time, second.evidence);
  assert.equal(await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg', { headers: { 'If-None-Match': `"${a.id}"` } }), db, bucket, a.id, now), null);
  assert.equal((await galleryImageResponse(new Request('https://pixovue.test/gallery.jpg'), db, bucket, a.id, now))?.status, 200);
});

test('materialization caps asset cache lifetime at the reviewed rights expiry', async () => {
  const { db, sqlite, bucket } = storage();
  seed(sqlite, 'short-rights', 'Q100', 'commons-object-1', 'approved', time + 75);
  const fixtureArtwork = galleryFixture(now).payload!.artworks[0]!;
  const bytes = new Uint8Array(await galleryFixtureImage(fixtureArtwork.image.id)!.arrayBuffer());
  const fetcher: typeof fetch = async () => new Response(bytes, { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(bytes.length) } });
  const asset = await materializeMasterpieceAsset(db, bucket, 'short-rights', candidate('commons-object-1'), provider, now, fetcher);
  assert.equal(asset?.expiresAt, time + 75);
  const response = await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, asset!.id, now);
  assert.equal(response?.status, 200);
  assert.match(response?.headers.get('Cache-Control') ?? '', /max-age=75/u);
});

test('imported fixed-path asset is served only after bounded bytes match its canonical SHA256 and approved rights', async () => {
  const { db, sqlite, bucket, objects } = storage();
  const seeded = seed(sqlite, 'imported-valid', 'Q100', 'commons-object-1', 'approved');
  const bytes = new Uint8Array(await galleryFixtureImage(galleryFixture(now).payload!.artworks[0]!.image.id)!.arrayBuffer());
  const id = await sha256Hex(bytes);
  const objectKey = `gallery/masterpieces/v1/${id}/imported.jpg`;
  await bucket.put(objectKey, bytes, { httpMetadata: { contentType: 'image/jpeg' }, customMetadata: {} });
  sqlite.prepare('INSERT INTO gallery_masterpiece_assets(id,object_key,width,height,size,expires_at) VALUES(?,?,?,?,?,?)')
    .run(id, objectKey, 128, 128, bytes.length, time + 3600);
  sqlite.prepare('INSERT INTO gallery_masterpiece_image_assets(image_key,asset_id,evidence_id) VALUES(?,?,?)')
    .run('imported-valid', id, seeded.evidence);
  const response = await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, id, now);
  assert.equal(response?.status, 200);
  assert.deepEqual(new Uint8Array(await response!.arrayBuffer()), bytes);

  const mismatchId = 'f'.repeat(64);
  const mismatchKey = `gallery/masterpieces/v1/${mismatchId}/imported.jpg`;
  await bucket.put(mismatchKey, bytes, { httpMetadata: { contentType: 'image/jpeg' }, customMetadata: {} });
  sqlite.prepare('INSERT INTO gallery_masterpiece_assets(id,object_key,width,height,size,expires_at) VALUES(?,?,?,?,?,?)')
    .run(mismatchId, mismatchKey, 128, 128, bytes.length, time + 3600);
  sqlite.prepare('INSERT INTO gallery_masterpiece_image_assets(image_key,asset_id,evidence_id) VALUES(?,?,?)')
    .run('imported-valid', mismatchId, seeded.evidence);
  assert.equal(await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, mismatchId, now), null);
  assert.equal(objects.has(mismatchKey), true, 'GET rejects but does not delete mismatched imported bytes');

  sqlite.prepare("UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=? WHERE evidence_id=?")
    .run(time, seeded.evidence);
  assert.equal(await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, id, now), null);
  await pruneMasterpieceAssets(db, bucket, now);
  assert.equal(objects.has(objectKey), false);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_masterpiece_assets WHERE id=?').get(id)?.n, 0);
  assert.equal(objects.has(mismatchKey), false);
});

test('pruning revoked masterpiece evidence removes only its new asset and preserves legacy Gallery assets', async () => {
  const { db, sqlite, bucket, objects } = storage();
  const seeded = seed(sqlite, 'prune-revoked', 'Q100', 'commons-object-1', 'approved');
  const fixtureArtwork = galleryFixture(now).payload!.artworks[0]!;
  const bytes = new Uint8Array(await galleryFixtureImage(fixtureArtwork.image.id)!.arrayBuffer());
  const fetcher: typeof fetch = async () => new Response(bytes, {
    headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(bytes.length) },
  });
  const masterpieceAsset = await materializeMasterpieceAsset(
    db, bucket, 'prune-revoked', candidate('commons-object-1'), provider, now, fetcher,
  );
  assert.ok(masterpieceAsset);
  const masterpieceKey = sqlite.prepare('SELECT object_key FROM gallery_masterpiece_assets WHERE id=?')
    .get(masterpieceAsset.id)?.object_key;
  assert.equal(typeof masterpieceKey, 'string');
  assert.ok(typeof masterpieceKey === 'string' && objects.has(masterpieceKey));

  const legacyId = 'c'.repeat(64);
  const legacyKey = `gallery/v1/${legacyId}/legacy.jpg`;
  const legacyBytes = new Uint8Array(16);
  await bucket.put(legacyKey, legacyBytes, {
    httpMetadata: { contentType: 'image/jpeg' }, customMetadata: { hash: legacyId },
  });
  sqlite.prepare('INSERT INTO gallery_assets(id,object_key,width,height,size,expires_at) VALUES(?,?,?,?,?,?)')
    .run(legacyId, legacyKey, 200, 100, legacyBytes.length, time + 3600);

  sqlite.prepare("UPDATE gallery_rights_evidence SET review_status='revoked',revoked_at=? WHERE evidence_id=?")
    .run(time, seeded.evidence);
  await pruneMasterpieceAssets(db, bucket, now);

  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_masterpiece_assets WHERE id=?')
    .get(masterpieceAsset.id)?.n, 0);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_masterpiece_image_assets WHERE asset_id=?')
    .get(masterpieceAsset.id)?.n, 0);
  assert.equal(objects.has(masterpieceKey), false);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM gallery_assets WHERE id=? AND object_key=?')
    .get(legacyId, legacyKey)?.n, 1);
  assert.equal(objects.has(legacyKey), true);
  assert.equal((await galleryImageResponse(new Request('https://pixovue.test/gallery.jpg'), db, bucket, legacyId, now))?.status, 200);
});

test('a replacement evidence revision cannot inherit the old image authorization', async () => {
  const { db, sqlite, bucket } = storage();
  const seeded = seed(sqlite, 'revisioned', 'Q100', 'commons-object-1', 'approved');
  const fixtureArtwork = galleryFixture(now).payload!.artworks[0]!;
  const bytes = new Uint8Array(await galleryFixtureImage(fixtureArtwork.image.id)!.arrayBuffer());
  const fetcher: typeof fetch = async () => new Response(bytes, { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(bytes.length) } });
  const first = await materializeMasterpieceAsset(db, bucket, 'revisioned', candidate('commons-object-1'), provider, now, fetcher);
  assert.ok(first);
  sqlite.prepare(`INSERT INTO gallery_rights_evidence(evidence_id,image_key,provider,provider_object_id,
    commons_pageid,revision_id,revision_sha1,file_timestamp,license_label,source_url,review_status,
    reviewer,policy_version,review_reason,reviewed_at,valid_from,valid_until,created_at,updated_at)
    VALUES('new-revision','revisioned','wikimedia','commons-object-1','12','34','abcdef0123456789',
    '2026-12-28T11:59:00Z','Public domain','https://commons.wikimedia.org/wiki/File:Test.jpg',
    'approved','reviewer-1','policy-1','reviewed',?,?,?, ?,?)`)
    .run(time - 30, time - 30, time + 7200, time - 30, time - 30);
  sqlite.prepare('UPDATE gallery_masterwork_images SET current_evidence_id=? WHERE image_key=?').run('new-revision', 'revisioned');
  assert.equal(await listMasterpieceWorks(db, now).then(rows => rows.length), 0);
  assert.equal(await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, first.id, now), null);
  const second = await materializeMasterpieceAsset(db, bucket, 'revisioned', candidate('commons-object-1'), provider, now, fetcher);
  assert.equal(second?.id, first.id);
  assert.equal(await listMasterpieceWorks(db, now).then(rows => rows.length), 1);
  assert.equal((await masterpieceImageResponse(new Request('https://pixovue.test/image.jpg'), db, bucket, first.id, now))?.status, 200);
});

test('an oversized reviewed 960px JPEG retries only the same reviewed Commons file at 500px', async () => {
  const { db, sqlite, bucket } = storage();
  seed(sqlite, 'small-retry', 'Q100', 'commons-object-1', 'approved');
  const fixtureArtwork = galleryFixture(now).payload!.artworks[0]!;
  const smallBytes = new Uint8Array(await galleryFixtureImage(fixtureArtwork.image.id)!.arrayBuffer());
  const original = candidate('commons-object-1');
  const smallUrl = original.image.url.replace('/960px-File.jpg', '/500px-File.jpg');
  const fetched: string[] = [];
  const fetcher: typeof fetch = async input => {
    const url = input instanceof Request ? input.url : input.toString();
    fetched.push(url);
    if (url === smallUrl)
      return new Response(smallBytes, { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(smallBytes.length) } });
    const oversized = new Uint8Array(524_289);
    return new Response(oversized, { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': String(oversized.length) } });
  };
  let metadataLoads = 0;
  const options: Parameters<typeof materializeMasterpieceAsset>[7] & {
    loadSmallThumbnail: () => Promise<{ thumbnail: { url: string; requestedWidth: number }; commonsPageId: number;
      sha1: string | null; fileTimestamp: string | null } | null>;
  } = { loadSmallThumbnail: async () => {
    metadataLoads++;
    return { thumbnail: { url: smallUrl, requestedWidth: 500 }, commonsPageId: 12,
      sha1: 'abcdef0123456789', fileTimestamp: '2026-12-28T11:59:00Z' };
  } };
  const asset = await materializeMasterpieceAsset(db, bucket, 'small-retry', original, provider, now, fetcher, options);
  assert.ok(asset);
  assert.equal(metadataLoads, 1);
  assert.deepEqual(fetched, [original.image.url, smallUrl]);
  assert.equal((await getMasterpieceWork(db, 'wikidata:Q100', now))?.artwork.sourceUrl,
    'https://commons.wikimedia.org/w/index.php?oldid=34');
});

test('small thumbnail fallback refuses different SHA1 or a different Commons file', async () => {
  const run = async (change: 'sha1' | 'file') => {
    const { db, sqlite, bucket } = storage();
    seed(sqlite, `small-retry-${change}`, 'Q100', 'commons-object-1', 'approved');
    const original = candidate('commons-object-1');
    const expectedUrl = original.image.url.replace('/960px-File.jpg', '/500px-File.jpg');
    const otherUrl = original.image.url.replace('File.jpg/960px-File.jpg', 'Other.jpg/500px-Other.jpg');
    const fetched: string[] = [];
    const fetcher: typeof fetch = async input => {
      fetched.push(input instanceof Request ? input.url : input.toString());
      return new Response(new Uint8Array(524_289), { headers: { 'Content-Type': 'image/jpeg', 'Content-Length': '524289' } });
    };
    const options: Parameters<typeof materializeMasterpieceAsset>[7] & {
      loadSmallThumbnail: () => Promise<{ thumbnail: { url: string; requestedWidth: number }; commonsPageId: number;
        sha1: string | null; fileTimestamp: string | null } | null>;
    } = { loadSmallThumbnail: async () => ({
      thumbnail: { url: change === 'file' ? otherUrl : expectedUrl, requestedWidth: 500 }, commonsPageId: 12,
      sha1: change === 'sha1' ? 'different-sha1' : 'abcdef0123456789', fileTimestamp: '2026-12-28T11:59:00Z',
    }) };
    const asset = await materializeMasterpieceAsset(db, bucket, `small-retry-${change}`, original, provider, now, fetcher, options);
    assert.equal(asset, null);
    assert.deepEqual(fetched, [original.image.url], `must not download the mismatched ${change} variant`);
  };
  await run('sha1');
  await run('file');
});
