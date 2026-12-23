CREATE TABLE IF NOT EXISTS scene_scoped_cache (
  scene TEXT NOT NULL,
  scope_key TEXT NOT NULL,
  json TEXT,
  expires_at INTEGER NOT NULL DEFAULT 0,
  lease_until INTEGER NOT NULL DEFAULT 0,
  lease_token TEXT,
  last_access INTEGER NOT NULL,
  PRIMARY KEY(scene, scope_key)
);
CREATE INDEX IF NOT EXISTS idx_scene_scoped_cache_last_access
  ON scene_scoped_cache(last_access);
CREATE TABLE IF NOT EXISTS scoped_fetch_state (
  source TEXT PRIMARY KEY,
  scope_key TEXT NOT NULL,
  last_attempt INTEGER NOT NULL
);
