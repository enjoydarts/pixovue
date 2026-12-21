CREATE TABLE IF NOT EXISTS infra_evidence_batches (
 producer TEXT NOT NULL CHECK(producer IN ('sifto','trendivis','pod-monitor')),
 batch_id TEXT NOT NULL,
 digest TEXT NOT NULL,
 received_at INTEGER NOT NULL,
 PRIMARY KEY(producer,batch_id)
);
CREATE INDEX IF NOT EXISTS infra_evidence_batches_retention ON infra_evidence_batches(received_at);
CREATE TABLE IF NOT EXISTS infra_evidence_windows (
 producer TEXT NOT NULL CHECK(producer IN ('sifto','trendivis','pod-monitor')),
 provider TEXT NOT NULL CHECK(provider IN ('gemini','mimo','otari','eodhd','jquants','pikapods')),
 route TEXT NOT NULL CHECK(route IN ('direct','openrouter','otari','other')),
 region TEXT NOT NULL,
 tier TEXT NOT NULL,
 operation TEXT NOT NULL,
 model TEXT NOT NULL DEFAULT '',
 bucket_id TEXT NOT NULL,
 window_end INTEGER NOT NULL,
 success_count INTEGER NOT NULL CHECK(success_count>=0),
 timeout_count INTEGER NOT NULL CHECK(timeout_count>=0),
 http_5xx INTEGER NOT NULL CHECK(http_5xx>=0),
 rate_limited INTEGER NOT NULL CHECK(rate_limited>=0),
 auth_or_quota INTEGER NOT NULL CHECK(auth_or_quota>=0),
 invalid_data_count INTEGER NOT NULL CHECK(invalid_data_count>=0),
 expected_requests INTEGER NOT NULL CHECK(expected_requests>=0),
 p95_ms INTEGER CHECK(p95_ms IS NULL OR p95_ms BETWEEN 0 AND 600000),
 last_success INTEGER,
 sampled_at INTEGER NOT NULL,
 digest TEXT NOT NULL,
 PRIMARY KEY(producer,provider,route,region,tier,operation,model,bucket_id)
);
CREATE INDEX IF NOT EXISTS infra_evidence_windows_recent ON infra_evidence_windows(window_end DESC,provider,producer);
CREATE TRIGGER IF NOT EXISTS infra_evidence_bucket_conflict
BEFORE INSERT ON infra_evidence_windows
WHEN EXISTS (SELECT 1 FROM infra_evidence_windows old WHERE old.producer=NEW.producer AND old.provider=NEW.provider AND old.route=NEW.route AND old.region=NEW.region AND old.tier=NEW.tier AND old.operation=NEW.operation AND old.model=NEW.model AND old.bucket_id=NEW.bucket_id AND old.digest<>NEW.digest)
BEGIN SELECT RAISE(ABORT,'evidence bucket conflict'); END;
CREATE TABLE IF NOT EXISTS infra_meta (key TEXT PRIMARY KEY, value INTEGER NOT NULL DEFAULT 0);
