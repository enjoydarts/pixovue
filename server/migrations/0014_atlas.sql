CREATE TABLE IF NOT EXISTS atlas_cohort (
  version TEXT NOT NULL,
  country TEXT NOT NULL CHECK(length(country)=2),
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  probe_id INTEGER NOT NULL CHECK(probe_id>0),
  asn INTEGER NOT NULL CHECK(asn>0),
  metadata_at INTEGER NOT NULL,
  PRIMARY KEY(version,country,af,probe_id)
);
CREATE INDEX IF NOT EXISTS atlas_cohort_active ON atlas_cohort(version,country,af);
CREATE INDEX IF NOT EXISTS atlas_cohort_metadata ON atlas_cohort(metadata_at);
CREATE TABLE IF NOT EXISTS atlas_registry (
  msm INTEGER PRIMARY KEY,
  root TEXT NOT NULL CHECK(root IN ('A','F','K')),
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  target TEXT NOT NULL,
  interval INTEGER NOT NULL CHECK(interval=240),
  valid INTEGER NOT NULL CHECK(valid IN (0,1)),
  checked_at INTEGER NOT NULL,
  next_check INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS atlas_probe_pages (
  country TEXT NOT NULL CHECK(length(country)=2),
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  checked_at INTEGER NOT NULL,
  selected_at INTEGER NOT NULL,
  PRIMARY KEY(country,af)
);

CREATE TABLE IF NOT EXISTS atlas_jobs (
  job_key TEXT PRIMARY KEY,
  window_end INTEGER NOT NULL,
  shard INTEGER NOT NULL CHECK(shard>=0),
  lease_until INTEGER NOT NULL DEFAULT 0,
  owner TEXT,
  state TEXT NOT NULL CHECK(state IN ('due','leased','done','failed')),
  next_due INTEGER NOT NULL,
  attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts>=0),
  last_error TEXT
);
CREATE INDEX IF NOT EXISTS atlas_jobs_due ON atlas_jobs(state,next_due,lease_until);
CREATE INDEX IF NOT EXISTS atlas_jobs_retention ON atlas_jobs(next_due);

CREATE TABLE IF NOT EXISTS atlas_windows (
  window_end INTEGER NOT NULL,
  country TEXT NOT NULL,
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  msm INTEGER NOT NULL,
  cohort_version TEXT NOT NULL,
  expected INTEGER NOT NULL CHECK(expected>=0),
  reporting INTEGER NOT NULL CHECK(reporting>=0),
  asns INTEGER NOT NULL CHECK(asns>=0),
  sent INTEGER NOT NULL CHECK(sent>=0),
  received INTEGER NOT NULL CHECK(received>=0 AND received<=sent),
  rtt_p50 REAL,
  rtt_p95 REAL,
  quality INTEGER NOT NULL CHECK(quality BETWEEN 0 AND 3),
  reason INTEGER NOT NULL CHECK(reason BETWEEN 0 AND 13),
  max_timestamp INTEGER,
  candidate INTEGER NOT NULL DEFAULT 0 CHECK(candidate BETWEEN 0 AND 7),
  evidence_json TEXT NOT NULL CHECK(length(evidence_json)<=512),
  PRIMARY KEY(country,af,msm,cohort_version,window_end)
);
CREATE INDEX IF NOT EXISTS atlas_windows_retention ON atlas_windows(window_end);
CREATE INDEX IF NOT EXISTS atlas_windows_baseline ON atlas_windows(country,af,msm,cohort_version,window_end);

CREATE TABLE IF NOT EXISTS atlas_baselines (
  country TEXT NOT NULL,
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  msm INTEGER NOT NULL,
  cohort_version TEXT NOT NULL,
  slot INTEGER NOT NULL CHECK(slot BETWEEN 0 AND 5),
  version TEXT NOT NULL,
  computed_at INTEGER NOT NULL,
  n_windows INTEGER NOT NULL,
  n_days INTEGER NOT NULL,
  median_rtt REAL,
  mad REAL,
  loss_median REAL,
  PRIMARY KEY(country,af,msm,cohort_version,slot)
);

CREATE TABLE IF NOT EXISTS atlas_region_state (
  country TEXT NOT NULL,
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  cohort_version TEXT NOT NULL,
  last_window INTEGER NOT NULL,
  state INTEGER NOT NULL CHECK(state BETWEEN 0 AND 3),
  last_known_state INTEGER,
  last_known_at INTEGER,
  abnormal_count INTEGER NOT NULL DEFAULT 0,
  normal_count INTEGER NOT NULL DEFAULT 0,
  kind TEXT CHECK(kind IS NULL OR kind IN ('loss','rtt','none')),
  region_json TEXT NOT NULL CHECK(length(region_json)<=2048),
  PRIMARY KEY(country,af,cohort_version)
);
CREATE INDEX IF NOT EXISTS atlas_baselines_retention ON atlas_baselines(computed_at);
CREATE INDEX IF NOT EXISTS atlas_region_state_window ON atlas_region_state(last_window);

CREATE TABLE IF NOT EXISTS atlas_snapshot (
  id INTEGER PRIMARY KEY CHECK(id=1),
  window_end INTEGER NOT NULL,
  revision INTEGER NOT NULL,
  fetched_at INTEGER NOT NULL,
  payload_json TEXT NOT NULL CHECK(length(payload_json)<=30000)
);

CREATE TABLE IF NOT EXISTS atlas_control (
  id INTEGER PRIMARY KEY CHECK(id=1),
  circuit_until INTEGER NOT NULL DEFAULT 0,
  failures INTEGER NOT NULL DEFAULT 0,
  last_error TEXT,
  last_attempt INTEGER NOT NULL DEFAULT 0,
  month_key TEXT,
  month_calls INTEGER NOT NULL DEFAULT 0 CHECK(month_calls>=0),
  month_rows_read_est INTEGER NOT NULL DEFAULT 0 CHECK(month_rows_read_est>=0),
  month_rows_written_est INTEGER NOT NULL DEFAULT 0 CHECK(month_rows_written_est>=0)
);
