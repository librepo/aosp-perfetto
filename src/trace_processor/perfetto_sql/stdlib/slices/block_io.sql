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

-- View tracking the number of IO requests remaining in the kernel IO queue or a block device
CREATE PERFETTO VIEW slice_block_io_requests_in_queue_or_device (
    -- timestamp when block_io_start or block_io_done happened
    ts INT,
    -- the device processing the IO request
    dev INT,
    -- the number of events in the kernel IO queue or the device
    req_in_queue_or_device INT
) AS
WITH
-- Temporary table for block_io_start event
block_io_start_slices AS (
    SELECT
      -- timestamp when this event happened
      ts,
      -- name of the event (block_io_start)
      name,
      -- device identifier (dev_t)
      args.int_value as dev,
      -- happening order of this event in the same event type for the device
      ROW_NUMBER() OVER (PARTITION BY args.int_value ORDER BY ts) as count
    FROM instant
    JOIN args ON instant.arg_set_id = args.arg_set_id AND args.key = 'dev'
    WHERE name = 'block_io_start'
),
-- Temporary table for block_io_done event
block_io_done_slices AS (
    SELECT
      -- timestamp when this event happened
      ts,
      -- name of the event (block_io_done)
      name,
      -- device identifier (dev_t)
      args.int_value as dev,
      -- happening order of this event in the same event type for the device
      ROW_NUMBER() OVER (PARTITION BY args.int_value ORDER BY ts) as count
    FROM instant
    JOIN args ON instant.arg_set_id = args.arg_set_id AND args.key = 'dev'
    WHERE name = 'block_io_done'
),
block_io_start_done_slices AS (
    SELECT * FROM block_io_start_slices
    UNION SELECT * FROM block_io_done_slices
    ORDER BY ts
)
SELECT
  ts,
  dev,
  -- TODO(b/378402293): change the calculation to use intervals_overlap_count once the macro can handle partitioned count
  CASE name
    WHEN 'block_io_start' THEN
      -- current order of block_io_start - last order of block_io_end
      count - IFNULL(MAX(count) FILTER(WHERE name = 'block_io_done') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0)
    ELSE
      -- last order of block_io_start - current order of block_io_end
      IFNULL(MAX(count) FILTER(WHERE name = 'block_io_start') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0) - count
  END as req_in_queue_or_device
FROM block_io_start_done_slices;
