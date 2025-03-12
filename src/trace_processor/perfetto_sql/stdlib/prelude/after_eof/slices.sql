INCLUDE PERFETTO MODULE prelude.after_eof.views;

CREATE PERFETTO FUNCTION slice_is_ancestor(
    -- Id of the potential ancestor slice.
    ancestor_id LONG,
    -- Id of the potential descendant slice.
    descendant_id LONG
)
-- Whether `ancestor_id` slice is an ancestor of `descendant_id`.
RETURNS BOOL AS
SELECT
  ancestor.track_id = descendant.track_id
  AND ancestor.ts <= descendant.ts
  AND (
    ancestor.dur = -1 OR ancestor.ts + ancestor.dur >= descendant.ts + descendant.dur
  )
FROM slice AS ancestor, slice AS descendant
WHERE
  ancestor.id = $ancestor_id AND descendant.id = $descendant_id;
