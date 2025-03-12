CREATE PERFETTO FUNCTION _slice_ancestor_and_self(
    -- Id of the slice.
    slice_id JOINID(slice.id)
)
RETURNS TABLE (
  -- Slice
  id JOINID(slice.id),
  -- Alias of `slice.ts`.
  ts TIMESTAMP,
  -- Alias of `slice.dur`.
  dur DURATION,
  -- Alias of `slice.track_id`.
  track_id JOINID(track.id),
  -- Alias of `slice.category`.
  category STRING,
  -- Alias of `slice.name`.
  name STRING,
  -- Alias of `slice.depth`.
  depth LONG,
  -- Alias of `slice.parent_id`.
  parent_id JOINID(slice.id),
  -- Alias of `slice.arg_set_id`.
  arg_set_id ARGSETID,
  -- Alias of `slice.thread_ts`.
  thread_ts TIMESTAMP,
  -- Alias of `slice.thread_dur`.
  thread_dur LONG
) AS
SELECT
  id,
  ts,
  dur,
  track_id,
  category,
  name,
  depth,
  parent_id,
  arg_set_id,
  thread_ts,
  thread_dur
FROM slice
WHERE
  id = $slice_id
UNION ALL
SELECT
  id,
  ts,
  dur,
  track_id,
  category,
  name,
  depth,
  parent_id,
  arg_set_id,
  thread_ts,
  thread_dur
FROM ancestor_slice($slice_id);

CREATE PERFETTO FUNCTION _slice_descendant_and_self(
    -- Id of the slice.
    slice_id JOINID(slice.id)
)
RETURNS TABLE (
  -- Slice
  id JOINID(slice.id),
  -- Alias of `slice.ts`.
  ts TIMESTAMP,
  -- Alias of `slice.dur`.
  dur DURATION,
  -- Track.
  track_id JOINID(track.id),
  -- Alias of `slice.category`.
  category STRING,
  -- Alias of `slice.name`.
  name STRING,
  -- Alias of `slice.depth`.
  depth LONG,
  -- Alias of `slice.parent_id`.
  parent_id JOINID(slice.id),
  -- Alias of `slice.arg_set_id`.
  arg_set_id ARGSETID,
  -- Alias of `slice.thread_ts`.
  thread_ts TIMESTAMP,
  -- Alias of `slice.thread_dur`.
  thread_dur LONG
) AS
SELECT
  id,
  ts,
  dur,
  track_id,
  category,
  name,
  depth,
  parent_id,
  arg_set_id,
  thread_ts,
  thread_dur
FROM slice
WHERE
  id = $slice_id
UNION ALL
SELECT
  id,
  ts,
  dur,
  track_id,
  category,
  name,
  depth,
  parent_id,
  arg_set_id,
  thread_ts,
  thread_dur
FROM descendant_slice($slice_id);

CREATE PERFETTO MACRO _slice_remove_nulls_and_reparent(
    -- Table or subquery containing a subset of the slice table. Required columns are
    -- (id LONG, parent_id LONG, depth LONG, <column_name>).
    slice_table TableOrSubQuery,
    -- Column name for which a NULL value indicates the row will be deleted.
    column_name ColumnName
)
-- The returned table has the schema (id LONG, parent_id LONG, depth LONG, <column_name>).
RETURNS TableOrSubQuery AS
(
  WITH
    _slice AS (
      SELECT
        *
      FROM $slice_table
      WHERE
        $column_name IS NOT NULL
    )
  SELECT
    id,
    parent_id,
    depth,
    $column_name
  FROM _slice
  WHERE
    depth = 0
  UNION ALL
  SELECT
    child.id,
    anc.id AS parent_id,
    max(iif(parent.$column_name IS NULL, 0, anc.depth)) AS depth,
    child.$column_name
  FROM _slice AS child, ancestor_slice(child.id) AS anc
  LEFT JOIN _slice AS parent
    ON parent.id = anc.id
  GROUP BY
    child.id
);
