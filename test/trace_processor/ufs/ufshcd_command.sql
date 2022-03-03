SELECT 
  ts
  value
FROM
  counter AS c
  LEFT JOIN
  counter_track AS ct
  ON c.track_id = ct.id
WHERE
  ct.name = "Ufs Cmd Queue Util"
ORDER BY ts
