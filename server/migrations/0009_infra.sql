CREATE TABLE IF NOT EXISTS infra_sources (
 id TEXT PRIMARY KEY, adapter TEXT NOT NULL, url TEXT NOT NULL, interval_s INTEGER NOT NULL,
 next_due INTEGER NOT NULL DEFAULT 0, lease_until INTEGER NOT NULL DEFAULT 0,
 etag TEXT, last_modified TEXT, last_attempt INTEGER, last_success INTEGER, last_complete INTEGER, error TEXT,
 revision INTEGER NOT NULL DEFAULT 0, disabled INTEGER NOT NULL DEFAULT 0,
 quality TEXT NOT NULL DEFAULT 'unavailable', components_json TEXT NOT NULL DEFAULT '[]',
 failures INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS infra_sources_due ON infra_sources(disabled,next_due,lease_until);
CREATE TABLE IF NOT EXISTS infra_services (
 id TEXT PRIMARY KEY, source_id TEXT NOT NULL, brand TEXT NOT NULL, priority INTEGER NOT NULL,
 scope_json TEXT NOT NULL DEFAULT '{}', enabled INTEGER NOT NULL DEFAULT 1, sort INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS infra_events (
 id TEXT PRIMARY KEY, source_id TEXT NOT NULL, external_id TEXT NOT NULL, kind TEXT NOT NULL,
 severity TEXT NOT NULL, phase TEXT NOT NULL, started_at INTEGER, updated_at INTEGER NOT NULL,
 ended_at INTEGER, title TEXT NOT NULL, url TEXT, detail_json TEXT NOT NULL DEFAULT '{}',
 normal_count INTEGER NOT NULL DEFAULT 0, UNIQUE(source_id,external_id)
);
CREATE INDEX IF NOT EXISTS infra_events_active ON infra_events(ended_at,updated_at DESC);
CREATE INDEX IF NOT EXISTS infra_events_source ON infra_events(source_id,ended_at);
CREATE TABLE IF NOT EXISTS infra_impacts(event_id TEXT NOT NULL, service_id TEXT NOT NULL, region TEXT NOT NULL DEFAULT '', component TEXT NOT NULL DEFAULT '', PRIMARY KEY(event_id,service_id,region,component));
CREATE INDEX IF NOT EXISTS infra_impacts_lookup ON infra_impacts(service_id,region,event_id);
CREATE TABLE IF NOT EXISTS infra_updates(event_id TEXT NOT NULL, revision TEXT NOT NULL, at INTEGER NOT NULL, body TEXT NOT NULL, PRIMARY KEY(event_id,revision));
CREATE TABLE IF NOT EXISTS infra_meta(key TEXT PRIMARY KEY,value TEXT NOT NULL);
INSERT OR IGNORE INTO infra_meta(key,value) VALUES('revision','0');
CREATE INDEX IF NOT EXISTS infra_updates_event ON infra_updates(event_id,at DESC);
