CREATE TABLE IF NOT EXISTS infra_logos (
 service_id TEXT NOT NULL,
 domain TEXT NOT NULL,
 variant TEXT NOT NULL DEFAULT 'dark',
 object_key TEXT NOT NULL,
 hash TEXT NOT NULL,
 hash_48 TEXT,
 hash_128 TEXT,
 expires_at INTEGER NOT NULL,
 manual INTEGER NOT NULL DEFAULT 0,
 updated_at INTEGER NOT NULL,
 PRIMARY KEY(domain,variant),
 UNIQUE(service_id,variant)
);
CREATE INDEX IF NOT EXISTS infra_logos_hash ON infra_logos(hash,expires_at);
CREATE TABLE IF NOT EXISTS infra_logo_budget (
 month TEXT PRIMARY KEY, reserved INTEGER NOT NULL DEFAULT 0,
 external_credits INTEGER NOT NULL DEFAULT 0, checked_at INTEGER
);
CREATE TABLE IF NOT EXISTS infra_admin_audit (
 id TEXT PRIMARY KEY, at INTEGER NOT NULL, action TEXT NOT NULL, target TEXT NOT NULL,
 result TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS infra_logo_attempts (
 service_id TEXT PRIMARY KEY,
 last_attempt INTEGER NOT NULL,
 next_due INTEGER NOT NULL,
 error TEXT
);
