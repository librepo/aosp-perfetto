INCLUDE PERFETTO MODULE intervals.overlap;

CREATE PERFETTO VIEW linux_active_block_io_operations_by_device (
  -- timestamp when block_io_start or block_io_done happened
  ts LONG,
  -- the number of IO operations in the kernel queue or the device
  ops_in_queue_or_device LONG,
  -- the device processing the IO operations
  dev LONG
) AS
WITH
  block_io_slice AS (
    SELECT
      slice.ts AS ts,
      slice.dur AS dur,
      extract_arg(track.dimension_arg_set_id, 'block_device') AS dev
    FROM slice
    JOIN track
      ON slice.track_id = track.id AND track.type = 'block_io'
  )
SELECT
  ts,
  value AS ops_in_queue_or_device,
  group_name AS dev
FROM intervals_overlap_count_by_group!(block_io_slice, ts, dur, dev);

CREATE PERFETTO FUNCTION linux_device_major_id(
    -- device id (userland dev_t value)
    dev LONG
)
-- 12 bits major id
RETURNS LONG AS
SELECT
  (
    $dev >> 8
  ) & (
    (
      1 << 12
    ) - 1
  );

CREATE PERFETTO FUNCTION linux_device_minor_id(
    -- device id (userland dev_t value)
    dev LONG
)
-- 20 bits minor id
RETURNS LONG AS
SELECT
  (
    $dev & (
      (
        1 << 8
      ) - 1
    )
  ) | (
    (
      $dev >> 20
    ) << 8
  );
