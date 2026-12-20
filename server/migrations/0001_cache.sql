CREATE TABLE IF NOT EXISTS scene_cache (
  scene TEXT PRIMARY KEY,
  json TEXT,
  expires_at INTEGER NOT NULL DEFAULT 0,
  lease_until INTEGER NOT NULL DEFAULT 0,
  lease_token TEXT
);
