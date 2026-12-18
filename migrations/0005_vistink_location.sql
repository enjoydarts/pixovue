CREATE TABLE IF NOT EXISTS vistink_location (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  json TEXT NOT NULL,
  last_success TEXT NOT NULL
);

INSERT OR IGNORE INTO providers(id,enabled,interval_sec,next_due_at,daily_quota)
VALUES ('vistink-location',0,900,NULL,96);
