SELECT
  ts,
  tid,
  cpu,
  CAST(key AS int) AS freq,
  int_value AS time_ms
FROM raw
JOIN thread USING (utid)
JOIN args USING (arg_set_id)
ORDER BY ts, tid, cpu, key;
-- SELECT
-- t.name,
-- tid,
-- c.ts,
-- c.value
-- FROM counter c
-- JOIN thread_counter_track t ON c.track_id = t.id
-- JOIN thread USING (utid)
-- ORDER BY c.ts, tid, t.name;
