PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS devices (
  id TEXT PRIMARY KEY,
  token_hash TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  enabled INTEGER NOT NULL DEFAULT 1,
  revision INTEGER NOT NULL DEFAULT 1,
  config_json TEXT NOT NULL DEFAULT '{}',
  last_seen_at TEXT
);
CREATE TABLE IF NOT EXISTS app_config (
  key TEXT PRIMARY KEY,
  json TEXT NOT NULL,
  revision INTEGER NOT NULL DEFAULT 1,
  updated_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS latest_metrics (
  id TEXT PRIMARY KEY,
  provider_id TEXT NOT NULL,
  json TEXT NOT NULL,
  fetched_at TEXT NOT NULL,
  generation INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS latest_metrics_provider_id ON latest_metrics(provider_id,id);
CREATE TABLE IF NOT EXISTS providers (
  id TEXT PRIMARY KEY,
  enabled INTEGER NOT NULL DEFAULT 0,
  interval_sec INTEGER NOT NULL DEFAULT 60,
  next_due_at TEXT,
  lease_until TEXT,
  lease_owner TEXT,
  generation INTEGER NOT NULL DEFAULT 0,
  fail_count INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS providers_due ON providers(enabled,next_due_at);
CREATE TABLE IF NOT EXISTS alert_events (
  id TEXT PRIMARY KEY,
  dedupe_key TEXT NOT NULL UNIQUE,
  metric_id TEXT NOT NULL,
  severity TEXT NOT NULL,
  body_json TEXT NOT NULL,
  created_at TEXT NOT NULL,
  expires_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS alerts_expiry ON alert_events(expires_at,created_at,id);
CREATE TABLE IF NOT EXISTS device_alerts (
  device_id TEXT NOT NULL REFERENCES devices(id),
  alert_id TEXT NOT NULL REFERENCES alert_events(id),
  expires_at TEXT NOT NULL,
  acked_at TEXT,
  PRIMARY KEY(device_id,alert_id)
);
CREATE INDEX IF NOT EXISTS device_alerts_pending ON device_alerts(device_id,acked_at,expires_at);
CREATE TABLE IF NOT EXISTS provider_runs (
  id TEXT PRIMARY KEY,
  provider_id TEXT NOT NULL,
  started_at TEXT NOT NULL,
  ended_at TEXT NOT NULL,
  outcome TEXT NOT NULL,
  calls INTEGER NOT NULL,
  rows_read INTEGER NOT NULL,
  rows_written INTEGER NOT NULL,
  error_code TEXT
);
CREATE INDEX IF NOT EXISTS provider_runs_recent ON provider_runs(provider_id,started_at DESC,id);
CREATE TABLE IF NOT EXISTS provider_usage_daily (
  provider_id TEXT NOT NULL,
  day_utc TEXT NOT NULL,
  calls INTEGER NOT NULL DEFAULT 0,
  units INTEGER NOT NULL DEFAULT 0,
  failures INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY(provider_id,day_utc)
);
CREATE TABLE IF NOT EXISTS publisher (
  key TEXT PRIMARY KEY,
  generation INTEGER NOT NULL DEFAULT 0,
  lease_until TEXT,
  owner TEXT,
  published_at TEXT
);
CREATE TABLE IF NOT EXISTS event_rules (
  id TEXT PRIMARY KEY,
  metric_id TEXT NOT NULL,
  config_json TEXT NOT NULL,
  enabled INTEGER NOT NULL DEFAULT 0,
  revision INTEGER NOT NULL DEFAULT 1
);
CREATE INDEX IF NOT EXISTS event_rules_metric ON event_rules(metric_id,enabled);
INSERT OR IGNORE INTO providers(id,enabled,interval_sec,next_due_at) VALUES
 ('fixture.core',1,60,NULL),('fixture.weather',1,300,NULL),('fixture.development',1,300,NULL);
