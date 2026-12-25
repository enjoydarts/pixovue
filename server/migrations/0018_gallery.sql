CREATE TABLE IF NOT EXISTS gallery_assets (
  id TEXT PRIMARY KEY,
  object_key TEXT NOT NULL,
  width INTEGER NOT NULL,
  height INTEGER NOT NULL,
  size INTEGER NOT NULL,
  expires_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_gallery_assets_expiry ON gallery_assets(expires_at);
CREATE TABLE IF NOT EXISTS gallery_asset_deletions (
  object_key TEXT PRIMARY KEY,
  due_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_gallery_asset_deletions_due ON gallery_asset_deletions(due_at);
CREATE TRIGGER IF NOT EXISTS gallery_assets_queue_replacement
AFTER UPDATE OF object_key ON gallery_assets
WHEN OLD.object_key <> NEW.object_key
BEGIN
  INSERT OR IGNORE INTO gallery_asset_deletions(object_key,due_at) VALUES(OLD.object_key,0);
END;
CREATE TRIGGER IF NOT EXISTS gallery_assets_queue_expiration
AFTER DELETE ON gallery_assets
BEGIN
  INSERT OR IGNORE INTO gallery_asset_deletions(object_key,due_at) VALUES(OLD.object_key,0);
END;
CREATE TABLE IF NOT EXISTS gallery_asset_sources (
  source_key TEXT PRIMARY KEY,
  asset_id TEXT NOT NULL REFERENCES gallery_assets(id) ON DELETE CASCADE
);
CREATE INDEX IF NOT EXISTS idx_gallery_asset_sources_asset ON gallery_asset_sources(asset_id);

CREATE TABLE IF NOT EXISTS gallery_provider_status (
  provider TEXT PRIMARY KEY,
  retry_at INTEGER NOT NULL DEFAULT 0,
  failures INTEGER NOT NULL DEFAULT 0,
  attempts INTEGER NOT NULL DEFAULT 0,
  successes INTEGER NOT NULL DEFAULT 0,
  eligible INTEGER NOT NULL DEFAULT 0,
  rejected INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS gallery_refresh_budget (
  day TEXT PRIMARY KEY,
  refreshes INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS gallery_artworks (
  id TEXT PRIMARY KEY,
  asset_id TEXT NOT NULL REFERENCES gallery_assets(id) ON DELETE CASCADE,
  json TEXT NOT NULL,
  saved_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_gallery_artworks_asset ON gallery_artworks(asset_id);

CREATE TABLE IF NOT EXISTS gallery_ai_budget (
  month TEXT PRIMARY KEY,
  reserved_microusd INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS gallery_localizations (
  cache_key TEXT PRIMARY KEY,
  json TEXT,
  next_attempt INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_gallery_localizations_expiry ON gallery_localizations(next_attempt);
