-- Thirty-day normalized history. EEW reports and raw XML are excluded.
CREATE TABLE IF NOT EXISTS seismic_history_reports (
  event_id TEXT NOT NULL,
  telegram_type TEXT NOT NULL,
  reported_at INTEGER NOT NULL,
  occurred_at INTEGER,
  maximum_rank INTEGER NOT NULL,
  canceled INTEGER NOT NULL,
  payload_json TEXT NOT NULL,
  PRIMARY KEY(event_id,telegram_type)
);
CREATE INDEX IF NOT EXISTS seismic_history_time ON seismic_history_reports(reported_at DESC,event_id);
CREATE TABLE IF NOT EXISTS seismic_history_observations (
  event_id TEXT NOT NULL,
  telegram_type TEXT NOT NULL,
  code TEXT NOT NULL,
  unit TEXT NOT NULL,
  name TEXT NOT NULL,
  intensity TEXT NOT NULL,
  rank INTEGER NOT NULL,
  PRIMARY KEY(event_id,telegram_type,code,unit)
);
CREATE INDEX IF NOT EXISTS seismic_observation_region ON seismic_history_observations(code,event_id);
CREATE TABLE IF NOT EXISTS tsunami_history_updates (
  event_id TEXT NOT NULL,
  telegram_type TEXT NOT NULL,
  reported_at INTEGER NOT NULL,
  payload_json TEXT NOT NULL,
  PRIMARY KEY(event_id,telegram_type,reported_at)
);
CREATE INDEX IF NOT EXISTS tsunami_history_time ON tsunami_history_updates(reported_at DESC,event_id);
CREATE TABLE IF NOT EXISTS seismic_history_coverage (
  slot TEXT PRIMARY KEY,
  covered_from INTEGER,
  as_of INTEGER NOT NULL,
  complete INTEGER NOT NULL
);
