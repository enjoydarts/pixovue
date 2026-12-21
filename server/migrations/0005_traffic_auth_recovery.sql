ALTER TABLE traffic_dispatches ADD COLUMN auth_rejected INTEGER NOT NULL DEFAULT 0 CHECK (auth_rejected IN (0,1));
