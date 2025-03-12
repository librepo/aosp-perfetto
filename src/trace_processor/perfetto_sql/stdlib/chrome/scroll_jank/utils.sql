INCLUDE PERFETTO MODULE chrome.event_latency;

CREATE PERFETTO FUNCTION _is_janky_frame(
    cur_gesture_id LONG,
    neighbour_gesture_id LONG,
    neighbour_ts TIMESTAMP,
    cur_gesture_begin_ts TIMESTAMP,
    cur_gesture_end_ts TIMESTAMP,
    cur_frame_exact DOUBLE,
    neighbour_frame_exact DOUBLE
)
-- Returns true if the frame was janky, false otherwise
RETURNS BOOL AS
SELECT
  CASE
    WHEN $cur_gesture_id != $neighbour_gesture_id
    OR $neighbour_ts IS NULL
    OR $neighbour_ts < $cur_gesture_begin_ts
    OR $neighbour_ts > $cur_gesture_end_ts
    THEN FALSE
    ELSE $cur_frame_exact > $neighbour_frame_exact + 0.5 + 1e-9
  END;

CREATE PERFETTO FUNCTION _jank_budget(
    cur_frame_exact DOUBLE,
    prev_frame_exact DOUBLE,
    next_frame_exact DOUBLE
)
RETURNS DOUBLE AS
-- We determine the difference between the frame count of the current frame
-- and its consecutive frames by subtracting with the frame_exact values. We
-- null check for cases when the neighbor frame count can be null for the
-- first and last frames.
--
-- Since a frame is considered janky, if the difference in the frame count
-- with its adjacent frame is greater than 0.5 (half a vsync) which means we
-- need to reduce the frame count by a value less than 0.5 of maximum
-- difference in frame count for it to be no longer janky. We subtract 1e-9 as
-- we want to output minimum amount required.
SELECT
  -- Otherwise return null
  coalesce(
    -- Could be null if next or previous is null.
    max(
      (
        $cur_frame_exact - $prev_frame_exact
      ),
      (
        $cur_frame_exact - $next_frame_exact
      )
    ),
    -- If one of them is null output the first non-null.
    (
      $cur_frame_exact - $prev_frame_exact
    ),
    (
      $cur_frame_exact - $next_frame_exact
    )
  ) - 0.5 - 1e-9;

CREATE PERFETTO FUNCTION chrome_select_long_task_slices(
    -- The name of slice.
    name STRING
)
RETURNS TABLE (
  -- Name of the interface of the IPC call.
  interface_name STRING,
  -- Hash of the IPC call.
  ipc_hash LONG,
  -- Message type (e.g. reply).
  message_type STRING,
  -- The slice id.
  id LONG
) AS
SELECT
  extract_arg(s.arg_set_id, "chrome_mojo_event_info.mojo_interface_tag") AS interface_name,
  extract_arg(arg_set_id, "chrome_mojo_event_info.ipc_hash") AS ipc_hash,
  CASE
    WHEN extract_arg(arg_set_id, "chrome_mojo_event_info.is_reply")
    THEN "reply"
    ELSE "message"
  END AS message_type,
  s.id
FROM slice AS s
WHERE
  category GLOB "*scheduler.long_tasks*" AND name = $name;
