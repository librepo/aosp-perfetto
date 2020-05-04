SELECT
  ts,
  tid,
  CAST(SUBSTR(instants.name, 18) AS int) AS cpu,
  CAST(key AS int) AS freq,
  int_value AS time_ms
FROM instants
JOIN thread ON (instants.ref = thread.utid)
JOIN args USING (arg_set_id)
WHERE instants.name LIKE "time_in_state.%"
ORDER BY ts, tid, cpu, key;
