CREATE TABLE IF NOT EXISTS geologkit_oauth_tokens (
  slot TEXT PRIMARY KEY CHECK (slot = 'journey'),
  ciphertext TEXT NOT NULL,
  access_expires_at INTEGER NOT NULL DEFAULT 0,
  lease_until INTEGER NOT NULL DEFAULT 0,
  lease_id TEXT,
  fence INTEGER NOT NULL DEFAULT 0
);
