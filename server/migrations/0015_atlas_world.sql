CREATE TABLE IF NOT EXISTS atlas_world_region (
  country TEXT NOT NULL CHECK(length(country)=2),
  af INTEGER NOT NULL CHECK(af IN (4,6)),
  window_end INTEGER NOT NULL,
  fetched_at INTEGER NOT NULL,
  as_of INTEGER,
  region_json TEXT NOT NULL CHECK(length(region_json)<=2048),
  cohort_version TEXT NOT NULL,
  PRIMARY KEY(country,af)
);
CREATE INDEX IF NOT EXISTS atlas_world_region_window ON atlas_world_region(window_end);
CREATE INDEX IF NOT EXISTS atlas_cohort_country_af ON atlas_cohort(country,af,version);
CREATE INDEX IF NOT EXISTS atlas_cohort_country_af_metadata ON atlas_cohort(country,af,metadata_at);

-- Recover complete country shards even if another shard timed out before the legacy snapshot publish.
-- Shard 0 owns JP/KR, shard 1 TW/SG, and shard 2 AU/US.
INSERT OR IGNORE INTO atlas_world_region(country,af,window_end,fetched_at,as_of,region_json,cohort_version)
SELECT state.country,state.af,state.last_window,job.next_due,
  (SELECT MAX(w.max_timestamp) FROM atlas_windows w WHERE w.country=state.country AND w.af=state.af
    AND w.cohort_version=state.cohort_version AND w.window_end=state.last_window),
  state.region_json,state.cohort_version
FROM atlas_region_state state
JOIN atlas_jobs job ON job.state='done' AND job.window_end=state.last_window
  AND ((job.shard=0 AND state.country IN ('JP','KR')) OR
       (job.shard=1 AND state.country IN ('TW','SG')) OR
       (job.shard=2 AND state.country IN ('AU','US')))
WHERE EXISTS(SELECT 1 FROM atlas_cohort cohort WHERE cohort.country=state.country AND cohort.af=state.af
  AND cohort.version=state.cohort_version)
  AND job.next_due=(SELECT MAX(done.next_due) FROM atlas_jobs done WHERE done.state='done' AND done.window_end=state.last_window
    AND done.shard=job.shard);

-- Backfill the last globally published window for older installations with no matching completed shard row.
INSERT OR IGNORE INTO atlas_world_region(country,af,window_end,fetched_at,as_of,region_json,cohort_version)
SELECT state.country,state.af,state.last_window,snapshot.fetched_at,
  (SELECT MAX(w.max_timestamp) FROM atlas_windows w WHERE w.country=state.country AND w.af=state.af
    AND w.cohort_version=state.cohort_version AND w.window_end=state.last_window),
  state.region_json,state.cohort_version
FROM atlas_region_state state
JOIN atlas_snapshot snapshot ON snapshot.id=1 AND snapshot.window_end=state.last_window
WHERE EXISTS(SELECT 1 FROM atlas_cohort cohort WHERE cohort.country=state.country AND cohort.af=state.af
  AND cohort.version=state.cohort_version);

CREATE TABLE IF NOT EXISTS atlas_world_snapshot (
  id INTEGER PRIMARY KEY CHECK(id=1),
  fetched_at INTEGER NOT NULL,
  payload_json TEXT NOT NULL CHECK(length(payload_json)<=30000)
);

CREATE TABLE IF NOT EXISTS atlas_world_schedule (
  country TEXT PRIMARY KEY CHECK(length(country)=2),
  next_sample INTEGER NOT NULL DEFAULT 0,
  last_attempt INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS atlas_world_schedule_due ON atlas_world_schedule(next_sample);

CREATE TABLE IF NOT EXISTS atlas_world_metadata_scan (
  id INTEGER PRIMARY KEY CHECK(id=1),
  countries TEXT NOT NULL,
  page INTEGER NOT NULL CHECK(page>=1),
  started_at INTEGER NOT NULL,
  candidates_json TEXT NOT NULL CHECK(length(candidates_json)<=40000)
);
