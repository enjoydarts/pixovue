CREATE TABLE IF NOT EXISTS gallery_masterworks (
  canonical_id TEXT PRIMARY KEY,
  qid TEXT NOT NULL UNIQUE,
  creator_qid TEXT,
  score REAL NOT NULL DEFAULT 0,
  work_json TEXT NOT NULL,
  state TEXT NOT NULL DEFAULT 'active' CHECK(state IN ('active','inactive')),
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS gallery_masterwork_aliases (
  canonical_id TEXT NOT NULL REFERENCES gallery_masterworks(canonical_id) ON DELETE CASCADE,
  provider TEXT NOT NULL,
  provider_object_id TEXT NOT NULL,
  legacy_artwork_id TEXT,
  match_method TEXT NOT NULL,
  confidence REAL NOT NULL CHECK(confidence >= 0 AND confidence <= 1),
  evidence_json TEXT NOT NULL,
  reviewed_at INTEGER NOT NULL,
  PRIMARY KEY(provider, provider_object_id)
);
CREATE UNIQUE INDEX IF NOT EXISTS idx_gallery_masterwork_alias_legacy
  ON gallery_masterwork_aliases(legacy_artwork_id) WHERE legacy_artwork_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS idx_gallery_masterwork_alias_canonical
  ON gallery_masterwork_aliases(canonical_id);

CREATE TABLE IF NOT EXISTS gallery_masterwork_images (
  image_key TEXT PRIMARY KEY,
  canonical_id TEXT NOT NULL REFERENCES gallery_masterworks(canonical_id) ON DELETE CASCADE,
  provider TEXT NOT NULL,
  provider_object_id TEXT NOT NULL,
  profile TEXT NOT NULL,
  source_url TEXT NOT NULL,
  image_url TEXT NOT NULL,
  legacy_artwork_id TEXT,
  artwork_json TEXT NOT NULL,
  priority INTEGER NOT NULL DEFAULT 0,
  active INTEGER NOT NULL DEFAULT 1 CHECK(active IN (0,1)),
  current_evidence_id TEXT,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  UNIQUE(provider, provider_object_id, profile)
);
CREATE INDEX IF NOT EXISTS idx_gallery_masterwork_images_work
  ON gallery_masterwork_images(canonical_id, active, priority DESC);
CREATE INDEX IF NOT EXISTS idx_gallery_masterwork_images_legacy
  ON gallery_masterwork_images(legacy_artwork_id);

CREATE TABLE IF NOT EXISTS gallery_rights_evidence (
  evidence_id TEXT PRIMARY KEY,
  image_key TEXT NOT NULL REFERENCES gallery_masterwork_images(image_key) ON DELETE CASCADE,
  provider TEXT NOT NULL,
  provider_object_id TEXT NOT NULL,
  commons_pageid TEXT,
  revision_id TEXT,
  revision_sha1 TEXT,
  file_timestamp TEXT,
  license_label TEXT,
  license_url TEXT,
  source_url TEXT NOT NULL,
  attribution TEXT,
  restrictions TEXT,
  review_status TEXT NOT NULL CHECK(review_status IN ('pending','approved','rejected','revoked','expired')),
  reviewer TEXT,
  policy_version TEXT NOT NULL,
  review_reason TEXT,
  reviewed_at INTEGER,
  valid_from INTEGER,
  valid_until INTEGER,
  revoked_at INTEGER,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  CHECK(valid_until IS NULL OR valid_from IS NULL OR valid_until > valid_from)
);
CREATE INDEX IF NOT EXISTS idx_gallery_rights_image_status
  ON gallery_rights_evidence(image_key, review_status, valid_until);
CREATE TRIGGER IF NOT EXISTS gallery_masterpiece_review_window_insert
BEFORE INSERT ON gallery_rights_evidence
WHEN NEW.review_status='approved' AND (
  NEW.reviewed_at IS NULL OR NEW.valid_until IS NULL OR NEW.valid_from IS NULL OR
  NEW.valid_until>NEW.reviewed_at+1209600 OR NEW.valid_until<=NEW.reviewed_at
)
BEGIN SELECT RAISE(ABORT,'invalid_masterpiece_review_window'); END;
CREATE TRIGGER IF NOT EXISTS gallery_masterpiece_review_window_update
BEFORE UPDATE OF review_status,reviewed_at,valid_from,valid_until ON gallery_rights_evidence
WHEN NEW.review_status='approved' AND (
  NEW.reviewed_at IS NULL OR NEW.valid_until IS NULL OR NEW.valid_from IS NULL OR
  NEW.valid_until>NEW.reviewed_at+1209600 OR NEW.valid_until<=NEW.reviewed_at
)
BEGIN SELECT RAISE(ABORT,'invalid_masterpiece_review_window'); END;

CREATE TABLE IF NOT EXISTS gallery_masterpiece_assets (
  id TEXT PRIMARY KEY,
  object_key TEXT NOT NULL UNIQUE,
  width INTEGER NOT NULL,
  height INTEGER NOT NULL,
  size INTEGER NOT NULL,
  expires_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_gallery_masterpiece_assets_expiry
  ON gallery_masterpiece_assets(expires_at);
CREATE TABLE IF NOT EXISTS gallery_masterpiece_image_assets (
  image_key TEXT NOT NULL REFERENCES gallery_masterwork_images(image_key) ON DELETE CASCADE,
  asset_id TEXT NOT NULL REFERENCES gallery_masterpiece_assets(id) ON DELETE CASCADE,
  evidence_id TEXT NOT NULL REFERENCES gallery_rights_evidence(evidence_id) ON DELETE CASCADE,
  PRIMARY KEY(image_key, asset_id, evidence_id)
);
CREATE INDEX IF NOT EXISTS idx_gallery_masterpiece_image_asset
  ON gallery_masterpiece_image_assets(asset_id);
