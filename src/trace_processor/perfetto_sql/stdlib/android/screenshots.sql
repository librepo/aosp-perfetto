CREATE PERFETTO TABLE android_screenshots (
  -- Id of the screenshot slice.
  id ID(slice.id),
  -- Slice timestamp.
  ts TIMESTAMP,
  -- Slice duration, should be typically 0 since screeenshot slices are of instant
  -- type.
  dur DURATION,
  -- Slice name.
  name STRING
) AS
SELECT
  slice.id AS id,
  slice.ts AS ts,
  slice.dur AS dur,
  slice.name AS name
FROM slice
JOIN args
  USING (arg_set_id)
WHERE
  slice.name = "Screenshot"
  AND slice.category = "android_screenshot"
  AND args.key = "screenshot.jpg_image";
