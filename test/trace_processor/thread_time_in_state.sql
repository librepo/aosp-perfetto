SELECT
  ts,
  tid,
  cpu_id AS cpu,
  freq,
  CAST(value AS INT) time_ms
FROM counter
JOIN thread_counter_track ON (counter.track_id = thread_counter_track.id)
JOIN cpu_freq ON (EXTRACT_ARG(counter.arg_set_id, 'cpu_freq_id') = cpu_freq.id)
JOIN thread USING (utid)
WHERE thread_counter_track.name = 'time_in_state'
ORDER By ts, tid, cpu, freq;
