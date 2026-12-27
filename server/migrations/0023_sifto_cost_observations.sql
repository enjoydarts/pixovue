-- Latest observed cumulative daily estimate; this is not a finalized daily total.
CREATE TABLE IF NOT EXISTS sifto_cost_observations (
  scope_key TEXT NOT NULL, date TEXT NOT NULL, observed_at INTEGER NOT NULL,
  usd REAL NOT NULL, calls INTEGER NOT NULL, PRIMARY KEY(scope_key,date)
);
CREATE INDEX IF NOT EXISTS sifto_cost_observations_age ON sifto_cost_observations(date);
