CREATE TABLE IF NOT EXISTS traffic_budget (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  cooldown_until INTEGER NOT NULL DEFAULT 0
);
INSERT OR IGNORE INTO traffic_budget (id, cooldown_until) VALUES (1, 0);

CREATE TABLE IF NOT EXISTS traffic_dispatches (
  dispatched_at INTEGER PRIMARY KEY
);
