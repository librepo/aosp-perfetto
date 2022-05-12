SELECT
  ts,
  value
FROM
  counter AS c
  JOIN
  counter_track AS ct
  ON c.track_id = ct.id
WHERE
  ct.name = "cp data"
ORDER BY ts
