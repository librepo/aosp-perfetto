INCLUDE PERFETTO MODULE slices.with_context;

INCLUDE PERFETTO MODULE intervals.overlap;

CREATE PERFETTO TABLE _slice_flattened AS
WITH
  root_slices AS (
    SELECT
      *
    FROM slice
    WHERE
      parent_id IS NULL
  ),
  child_slices AS (
    SELECT
      anc.id AS root_id,
      slice.*
    FROM slice, ancestor_slice(slice.id) AS anc
    WHERE
      slice.parent_id IS NOT NULL
  ),
  flat_slices AS (
    SELECT
      root_id,
      id,
      ts,
      dur
    FROM _intervals_flatten !(_intervals_merge_root_and_children!(root_slices, child_slices))
  )
SELECT
  id AS slice_id,
  flat_slices.ts,
  flat_slices.dur,
  depth,
  name,
  root_id,
  track_id,
  utid,
  tid,
  thread_name,
  upid,
  pid,
  process_name
FROM flat_slices
JOIN thread_slice
  USING (id);

CREATE PERFETTO INDEX _slice_flattened_id_idx ON _slice_flattened(slice_id);

CREATE PERFETTO INDEX _slice_flattened_ts_idx ON _slice_flattened(ts);
