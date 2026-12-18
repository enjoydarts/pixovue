CREATE TABLE IF NOT EXISTS alert_state (
  key TEXT PRIMARY KEY,
  json TEXT NOT NULL,
  updated_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS provider_runs_by_time ON provider_runs(started_at DESC, id DESC);
