SELECT value FROM stats WHERE name = 'symbolization_build_id_not_found'
UNION ALL
SELECT str_value FROM metadata WHERE name = 'symbolization_errors'
