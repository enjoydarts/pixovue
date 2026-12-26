-- These legacy rows lacked owner, period and consent provenance. New reads
-- use the private scopes in scene_scoped_cache.
DELETE FROM scene_cache WHERE scene IN ('journey', 'cost');
