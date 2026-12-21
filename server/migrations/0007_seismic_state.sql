-- Normalized earthquake history, tsunami forecast-area state and recovery cursors.
-- Never store EEW, raw XML, credentials, ticket URLs or precise device positions.
CREATE TABLE IF NOT EXISTS seismic_recovery (
  slot TEXT PRIMARY KEY,
  revision INTEGER NOT NULL,
  state_json TEXT NOT NULL CHECK(length(state_json) <= 900000),
  updated_at INTEGER NOT NULL
);
