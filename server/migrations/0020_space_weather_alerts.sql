CREATE TABLE IF NOT EXISTS space_weather_alerts_control (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  revision INTEGER NOT NULL DEFAULT 0,
  snapshot_json TEXT,
  updated_at INTEGER NOT NULL DEFAULT 0,
  owner TEXT,
  lease_until INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS space_weather_alerts_feed (
  feed TEXT PRIMARY KEY,
  data_json TEXT,
  fetched_at INTEGER,
  observed_at INTEGER,
  issued_at INTEGER,
  next_due INTEGER NOT NULL DEFAULT 0,
  failures INTEGER NOT NULL DEFAULT 0,
  circuit_until INTEGER NOT NULL DEFAULT 0,
  etag TEXT,
  last_modified TEXT,
  reason TEXT
);
CREATE INDEX IF NOT EXISTS idx_space_weather_alerts_feed_due
  ON space_weather_alerts_feed(next_due, circuit_until);

INSERT OR IGNORE INTO space_weather_alerts_control(id, revision, updated_at, lease_until)
VALUES (1, 0, 0, 0);
