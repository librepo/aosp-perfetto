--
-- Copyright 2024 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

INCLUDE PERFETTO MODULE intervals.overlap;

-- View tracking the number of IO operations remaining in the kernel IO queue or
-- a block device
CREATE PERFETTO VIEW linux_active_block_io_operations_by_device (
  -- timestamp when block_io_start or block_io_done happened
  ts LONG,
  -- the number of IO operations in the kernel queue or the device
  ops_in_queue_or_device LONG,
  -- the device processing the IO operations
  dev LONG
) AS
WITH
block_io_track AS (
  SELECT track.id, args.int_value as dev
  FROM track
  JOIN args ON track.dimension_arg_set_id = args.arg_set_id
    AND args.key = 'block_device'
  WHERE track.classification = 'block_io'
),
block_io_slice AS (
  SELECT ts, dur, dev
  FROM slice
  JOIN block_io_track ON slice.track_id = block_io_track.id
)
SELECT
  ts,
  value as ops_in_queue_or_device,
  group_name as dev
FROM intervals_overlap_count_by_group!(block_io_slice, ts, dur, dev);
