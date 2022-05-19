--
-- Copyright 2022 The Android Open Source Project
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
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.

-- The final table includes the time between the arrival of gesture update
-- input timestamp, and the time it started being processed by CrBrowserMain.


-- Get all InputLatency::GestureScrollUpdate events, to use their
-- flows later on to decide how much time we waited from queueing the event
-- until we started processing it.
DROP VIEW IF EXISTS valid_gesture_updates;
CREATE VIEW valid_gesture_updates AS
  SELECT
    name,
    EXTRACT_ARG(
      arg_set_id, 'chrome_latency_info.trace_id'
    ) as trace_id,
    ts
  FROM
    slice
  WHERE
    name = 'InputLatency::GestureScrollUpdate'
    AND EXTRACT_ARG(
      arg_set_id, "chrome_latency_info.is_coalesced"
    )= 0;

-- Get all flows where trace_ids are not -1, as those are faulty
-- then join with the GestureScrollUpdate table to get only slices
-- associated with update events
DROP VIEW IF EXISTS flow_slices_for_gestures;
CREATE VIEW flow_slices_for_gestures AS
  SELECT
    slice.ts,
    EXTRACT_ARG(
      slice.arg_set_id, 'chrome_latency_info.trace_id'
    ) as trace_id,
    slice.arg_set_id,
    slice.id
  FROM 
    slice
    JOIN valid_gesture_updates ON valid_gesture_updates.trace_id = EXTRACT_ARG(
      slice.arg_set_id, 'chrome_latency_info.trace_id'
    )
  WHERE
    slice.name = 'LatencyInfo.Flow'
    AND EXTRACT_ARG(
      slice.arg_set_id, 'chrome_latency_info.trace_id'
    ) != -1;

-- Index all flows per trace_id, to get the first flow event per input
-- GestureScrollUpdate, this will later be used to calculate the time
-- from receiving input to the first flow event appearing.
DROP TABLE IF EXISTS indexed_flow_per_gesture;
CREATE TABLE indexed_flow_per_gesture AS
  SELECT 
    ts,
    trace_id,
    arg_set_id,
    id,
    ROW_NUMBER() OVER (
      PARTITION BY trace_id
      ORDER BY
        ts ASC
    ) AS flow_order
  FROM
    flow_slices_for_gestures;

-- Get the first flow event per gesture
DROP VIEW IF EXISTS first_flow_per_gesture;
CREATE VIEW first_flow_per_gesture AS
  SELECT
    *
  FROM
    indexed_flow_per_gesture
  WHERE
    flow_order = 1;

-- The decision for processing on the main thread for a frame can be
-- instant, or blocked by the renderer in case rendering is needed
-- calculate whether the event was dispatched instantly to main thread
-- or blocked
DROP VIEW IF EXISTS categorized_first_flow_events;
CREATE VIEW categorized_first_flow_events AS
  SELECT 
    *,
    CASE WHEN (
      SELECT
        COUNT() 
      FROM
        ancestor_slice(first_flow_per_gesture.id) ancestor_slices
      WHERE
        -- sendTouchEvent means the event wasn't delayed by the renderer
        ancestor_slices.name GLOB "*sendTouchEvent*"
    ) = 1 THEN false ELSE true END AS blocked_gesture
  FROM
    first_flow_per_gesture;

-- For cases where it's not blocked, get the timestamp of input as the
-- beginning of time we theoretically could have started processing
-- the input event, which is the timestamp of the GestureScrollUpdate event
-- otherwise fall back to the top level slice to check the timestamp
-- of it's calling flow
DROP VIEW IF EXISTS begin_end_schedueling_window;
CREATE VIEW begin_end_schedueling_window AS
  SELECT
    categorized_first_flow_events.ts AS window_end,
    -- If blocked, get the flow_out slice's timestamp as our beginning
    -- given that the flow_in is coming to our toplevel parent task
    CASE WHEN blocked_gesture THEN (
      SELECT
        ts
      FROM
        slice
      WHERE
        id = (
          SELECT
            slice_out
          from
            flow
          WHERE
            slice_in = (
              SELECT
                id
              FROM
                ancestor_slice(
                  categorized_first_flow_events.id
                ) ancestor_slices
              WHERE
                ancestor_slices.name GLOB "*ThreadControllerImpl::RunTask*"
            )
        )
    ) ELSE (
      SELECT
        valid_gesture_updates.ts
      FROM
        valid_gesture_updates
      WHERE
        valid_gesture_updates.trace_id = categorized_first_flow_events.trace_id
    ) END AS window_start,
    blocked_gesture
  FROM 
    categorized_first_flow_events;
