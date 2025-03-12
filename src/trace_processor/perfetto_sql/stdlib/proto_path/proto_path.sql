CREATE PERFETTO FUNCTION _proto_path_to_frame(
    -- Id of the path in EXPERIMENTAL_PROTO_PATH.
    path_id LONG
)
-- Stack with one frame
RETURNS BYTES AS
SELECT
  cat_stacks(
    'event.name:' || extract_arg(arg_set_id, 'event.name'),
    'event.category:' || extract_arg(arg_set_id, 'event.category'),
    field_name,
    field_type
  )
FROM experimental_proto_path
WHERE
  id = $path_id;

CREATE PERFETTO FUNCTION _proto_path_to_stack(
    -- Id of the path in EXPERIMENTAL_PROTO_PATH that will be the leaf in the returned stack.
    path_id LONG
)
-- Stack
RETURNS BYTES AS
WITH
  r AS (
    -- Starting at the given path_id generate a stack
    SELECT
      experimental_proto_path_to_frame($path_id) AS stack,
      parent_id AS parent_id
    FROM experimental_proto_path AS p
    WHERE
      id = $path_id
    UNION ALL
    -- And recursively add parent paths to the stack
    SELECT
      cat_stacks(experimental_proto_path_to_frame(p.id), c.stack) AS stack,
      p.parent_id AS parent_id
    FROM experimental_proto_path AS p, r AS c
    WHERE
      p.id = c.parent_id
  )
-- Select only the last row in the recursion (the one that stopped it because
-- it had no parent, i.e. the root) as this will be the row that has the full
-- stack. All the others will only have partial stacks.
SELECT
  stack
FROM r
WHERE
  parent_id IS NULL;
