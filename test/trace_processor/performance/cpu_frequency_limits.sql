SELECT
  ts,
  value, 
  name
FROM
  counter AS c
  LEFT JOIN
  cpu_counter_track AS t
  ON c.track_id = t.id
ORDER BY ts, value;
