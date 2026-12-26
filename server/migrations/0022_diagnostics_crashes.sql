CREATE TABLE IF NOT EXISTS diagnostics_crashes (
  device_id_hash TEXT NOT NULL CHECK(length(device_id_hash)=64),
  record_id TEXT NOT NULL CHECK(length(record_id)=34),
  received_at INTEGER NOT NULL,
  firmware_version TEXT,
  reset_reason_raw INTEGER NOT NULL,
  payload_json TEXT NOT NULL CHECK(length(payload_json)<=4096),
  PRIMARY KEY(device_id_hash,record_id)
);
CREATE INDEX IF NOT EXISTS diagnostics_crashes_retention_idx ON diagnostics_crashes(received_at);
