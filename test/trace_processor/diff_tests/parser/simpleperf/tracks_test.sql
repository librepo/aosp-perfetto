SELECT
  name, 
  parent_id,
  source_arg_set_id,
  machine_id,
  unit,
  description,
  perf_session_id,
  cpu,
  is_timebase
FROM perf_counter_track
ORDER BY perf_session_id, name, cpu;
