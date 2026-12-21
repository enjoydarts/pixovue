CREATE TABLE IF NOT EXISTS dmdata_socket_rate (
  device_hash TEXT PRIMARY KEY,
  next_at INTEGER NOT NULL
);
