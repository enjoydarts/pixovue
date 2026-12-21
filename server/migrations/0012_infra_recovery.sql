CREATE TABLE IF NOT EXISTS infra_source_observations (
 source_id TEXT PRIMARY KEY,
 observed_at INTEGER NOT NULL,
 expires_at INTEGER NOT NULL,
 evidence_json TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS infra_source_targets (
 source_id TEXT NOT NULL,
 target_id TEXT NOT NULL,
 url TEXT NOT NULL,
 etag TEXT,
 last_modified TEXT,
 last_attempt INTEGER,
 last_success INTEGER,
 last_complete INTEGER,
 next_due INTEGER NOT NULL DEFAULT 0,
 error TEXT,
 PRIMARY KEY(source_id,target_id)
);
CREATE TABLE IF NOT EXISTS infra_rendered_status (
 source_id TEXT PRIMARY KEY,
 observed_at INTEGER NOT NULL,
 expires_at INTEGER NOT NULL,
 payload_json TEXT NOT NULL
);
