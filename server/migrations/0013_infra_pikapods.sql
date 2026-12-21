CREATE TABLE IF NOT EXISTS infra_pikapods (
 id INTEGER PRIMARY KEY CHECK (id = 1),
 last_attempt INTEGER NOT NULL,
 observed_at INTEGER,
 expires_at INTEGER,
 evidence_json TEXT
);
