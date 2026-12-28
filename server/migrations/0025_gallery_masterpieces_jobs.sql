-- Candidate observations are independent of the operator's review decisions.
CREATE TABLE gallery_masterpiece_candidates (
  qid TEXT PRIMARY KEY,
  observation_json TEXT,
  checked_at INTEGER,
  next_attempt INTEGER NOT NULL DEFAULT 0,
  CHECK (observation_json IS NULL OR json_valid(observation_json))
);
CREATE INDEX gallery_masterpiece_candidates_due ON gallery_masterpiece_candidates(next_attempt, qid);

CREATE TABLE gallery_masterpiece_job_state (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  next_at INTEGER NOT NULL DEFAULT 0,
  lease_until INTEGER NOT NULL DEFAULT 0,
  lease_token TEXT,
  failures INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE gallery_masterpiece_image_checks (
  image_key TEXT PRIMARY KEY REFERENCES gallery_masterwork_images(image_key) ON DELETE CASCADE,
  checked_at INTEGER,
  next_attempt INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE gallery_masterpiece_scores (
  qid TEXT NOT NULL,
  period_start TEXT NOT NULL,
  period_end TEXT NOT NULL,
  en_views INTEGER,
  ja_views INTEGER,
  sitelinks INTEGER,
  coverage REAL NOT NULL CHECK (coverage BETWEEN 0 AND 1),
  score REAL CHECK (score BETWEEN 0 AND 1),
  score_version TEXT NOT NULL,
  updated_at INTEGER NOT NULL,
  PRIMARY KEY (qid,period_start)
);
