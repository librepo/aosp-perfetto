SELECT ts, value
FROM counter
WHERE track_id
IN
( SELECT id
FROM
energy_counter_track )
ORDER BY ts
