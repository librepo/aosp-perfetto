INCLUDE PERFETTO MODULE callstacks.stack_profile;

CREATE PERFETTO TABLE _appleos_instruments_raw_callstacks AS
SELECT
  *
FROM _callstacks_for_callsites!((
  SELECT p.callsite_id
  FROM instruments_sample p
)) AS c
ORDER BY
  c.id;

CREATE PERFETTO TABLE appleos_instruments_samples_summary_tree (
  -- The id of the callstack. A callstack in this context
  -- is a unique set of frames up to the root.
  id LONG,
  -- The id of the parent callstack for this callstack.
  parent_id LONG,
  -- The function name of the frame for this callstack.
  name STRING,
  -- The name of the mapping containing the frame. This
  -- can be a native binary, library, or JIT.
  mapping_name STRING,
  -- The name of the file containing the function.
  source_file STRING,
  -- The line number in the file the function is located at.
  line_number LONG,
  -- The number of samples with this function as the leaf
  -- frame.
  self_count LONG,
  -- The number of samples with this function appearing
  -- anywhere on the callstack.
  cumulative_count LONG
) AS
SELECT
  r.*,
  a.cumulative_count
FROM _callstacks_self_to_cumulative!((
  SELECT id, parent_id, self_count
  FROM _appleos_instruments_raw_callstacks
)) AS a
JOIN _appleos_instruments_raw_callstacks AS r
  USING (id)
ORDER BY
  r.id;
