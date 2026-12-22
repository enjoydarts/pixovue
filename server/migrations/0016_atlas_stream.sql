CREATE TABLE IF NOT EXISTS atlas_stream_region (
  country TEXT NOT NULL CHECK(length(country)=2),
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  window_end INTEGER NOT NULL,
  fetched_at INTEGER NOT NULL,
  as_of INTEGER,
  region_json TEXT NOT NULL CHECK(length(region_json)<=2048),
  cohort_version TEXT NOT NULL,
  PRIMARY KEY(country,af)
);
CREATE INDEX IF NOT EXISTS atlas_stream_region_window ON atlas_stream_region(window_end);

CREATE TABLE IF NOT EXISTS atlas_stream_snapshot (
  id INTEGER PRIMARY KEY CHECK(id=1),
  fetched_at INTEGER NOT NULL,
  payload_json TEXT NOT NULL CHECK(length(payload_json)<=30000)
);
