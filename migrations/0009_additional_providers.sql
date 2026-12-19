INSERT OR IGNORE INTO providers(id,enabled,interval_sec,next_due_at,daily_quota) VALUES
 ('market-calendar',0,300,NULL,288),
 ('jquants-topix',0,3600,NULL,24),
 ('macro-calendar',0,3600,NULL,24),
 ('cloudflare-billing',0,1800,NULL,48),
 ('sifto',0,300,NULL,288);
