SELECT 
  ts
  value
FROM
  counter AS c
  LEFT JOIN
  counter_track AS t
  ON c.track_id = t.id
WHERE
  ct.name = "Ufs Cmd Queue Util"
ORDER BY ts
