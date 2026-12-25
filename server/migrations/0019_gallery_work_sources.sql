CREATE TABLE IF NOT EXISTS gallery_work_sources (
  id TEXT PRIMARY KEY,
  image_id TEXT NOT NULL,
  candidate_json TEXT NOT NULL,
  saved_at INTEGER NOT NULL,
  next_attempt INTEGER NOT NULL DEFAULT 0,
  failures INTEGER NOT NULL DEFAULT 0,
  lease_token TEXT
);
CREATE INDEX IF NOT EXISTS idx_gallery_work_sources_saved ON gallery_work_sources(saved_at);

CREATE TABLE IF NOT EXISTS gallery_restore_budget (
  day TEXT PRIMARY KEY,
  attempts INTEGER NOT NULL
);
