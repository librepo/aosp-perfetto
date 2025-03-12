INCLUDE PERFETTO MODULE slices.with_context;

CREATE PERFETTO TABLE pixel_camera_frames (
  -- Unique identifier for this slice.
  id ID(slice.id),
  -- Start timestamp of the slice.
  ts TIMESTAMP,
  -- Duration of the slice execution.
  dur DURATION,
  -- Track ID for this slice.
  track_id JOINID(track.id),
  -- Thread ID (utid) executing this slice.
  utid JOINID(thread.id),
  -- Name of the thread executing this slice.
  thread_name STRING,
  -- Name of the processing node in the Camera graph.
  node STRING,
  -- Port group name for the node.
  port_group STRING,
  -- Frame number being processed.
  frame_number LONG,
  -- Camera ID associated with this slice.
  cam_id LONG
) AS
SELECT
  id,
  ts,
  dur,
  track_id,
  utid,
  thread_name,
  -- Slices follow the pattern "camX_Y:Z (frame N)" where X is the camera ID,
  -- Y is the node name, Z is the port group, and N is the frame number
  substr(str_split(name, ':', 0), 6) AS node,
  str_split(str_split(name, ':', 1), ' (', 0) AS port_group,
  cast_int!(STR_SPLIT(STR_SPLIT(name, '(frame', 1), ')', 0)) AS frame_number,
  cast_int!(STR_SPLIT(STR_SPLIT(name, 'cam', 1), '_', 0)) AS cam_id
FROM thread_slice
-- Only include slices matching the Camera graph pattern and with valid durations
WHERE
  name GLOB 'cam*_*:* (frame *)' AND dur != -1;
