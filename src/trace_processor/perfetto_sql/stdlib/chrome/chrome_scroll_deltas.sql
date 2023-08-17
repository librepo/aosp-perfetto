-- Copyright 2023 The Android Open Source Project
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

SELECT RUN_METRIC('chrome/chrome_scroll_jank_v3.sql');

CREATE VIEW internal_non_coalesced_scrolls AS
SELECT
  id AS slice_id,
  scroll_update_id,
  start_ts AS ts
FROM chrome_gesture_scrolls
WHERE is_coalesced = False;

-- Collects all (coalesced and uncoalesced) scrolling offsets, which are
-- associated with a  specific scroll update id/GestureScrollUpdate slice. These
-- are the scrolling offsets used for both user and applied offset calculations.
CREATE VIEW internal_scaled_original_delta AS
SELECT
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.original_delta_y') AS offset_y,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.original_delta_y') IS NOT NULL AS is_coalesced
FROM slices
WHERE name = "TranslateAndScaleWebInputEvent";

-- Collects all of the coalesced input events, including timestamp and the
-- specific scroll update id. This is to filter for coalesced deltas.
CREATE VIEW internal_coalesced_scroll_update_ids AS
SELECT
  slice_id,
  ts,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.coalesced_to_trace_id') AS coalesced_to_trace_id,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id
FROM slices
WHERE name = "WebCoalescedInputEvent::CoalesceWith" AND
  coalesced_to_trace_id IS NOT NULL;

-- Combines the offsets with the coalesced scroll updates.
CREATE VIEW internal_scaled_coalesced_delta AS
SELECT
  slice_id,
  internal_coalesced_scroll_update_ids.coalesced_to_trace_id AS scroll_update_id,
  ts,
  internal_scaled_original_delta.offset_y AS offset_y,
  TRUE AS is_coalesced
FROM internal_coalesced_scroll_update_ids
LEFT JOIN internal_scaled_original_delta
  USING (scroll_update_id);

-- Calculates scrolling deltas for coalesced and non-coalesced user scroll
-- events. These are the events corresponding with the user's actual activity.
--
-- @column slice_id                  Id of the associated scroll slice
-- @column scroll_update_id          Trace Id associated with the scroll.
-- @column ts                        Timestamp the of the scroll event.
-- @column offset_y                  The scrolling delta in pixel position as
--                                   produced by the user.
CREATE TABLE chrome_user_scroll_deltas AS
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y
FROM internal_non_coalesced_scrolls
INNER JOIN internal_scaled_original_delta
  USING (scroll_update_id)
WHERE offset_y IS NOT NULL
UNION
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y
FROM internal_scaled_coalesced_delta
WHERE offset_y IS NOT NULL
ORDER BY scroll_update_id, ts;

-- Calculates scrolling deltas for the actual (applied) scroll events. These are
-- not necessarily inclusive of all user scroll events, rather those scroll
-- events that are actually processed.
--
-- @column scroll_update_ids         Trace Ids associated with the input events,
--                                   as multiple may occur at the same time.
-- @column ts                        Timestamp the of the start of the
--                                   GestureScrollUpdate event.
-- @column applied_delta_y           The scrolling delta as processed by Chrome.
CREATE TABLE chrome_applied_scroll_deltas AS
WITH
  scroll_ids_tbl AS (
    SELECT
      scroll_update_id_args.scroll_update_id,
      scroll_update_id_args.scroll_update_ids
    FROM slices
    LEFT JOIN
      (
        SELECT
          arg_set_id,
          int_value AS scroll_update_id,
          group_concat(int_value, ', ') OVER (PARTITION BY arg_set_id) AS scroll_update_ids
        FROM args
        WHERE flat_key LIKE 'scroll_deltas.trace_ids_in_gpu_frame'
      ) AS scroll_update_id_args
      USING (arg_set_id)
    WHERE slices.name = 'PresentedFrameInformation'
  ),
  scaled_applied_delta_result AS (
    SELECT
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id,
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.provided_to_compositor_delta_y')
        AS scaled_provided_to_compositor_delta_y,
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.visual_offset_y') AS scaled_visual_offset
    FROM slices
    WHERE name = 'InputHandlerProxy::HandleGestureScrollUpdate_Result'
  ),
  deltas AS (
    SELECT
      *,
      scaled_visual_offset - LAG(scaled_visual_offset)
        OVER (ORDER BY internal_non_coalesced_scrolls.slice_id) AS scaled_applied_delta_y
    FROM internal_non_coalesced_scrolls
    LEFT JOIN internal_scaled_original_delta
      USING (scroll_update_id)
    LEFT JOIN internal_scaled_coalesced_delta
      USING (scroll_update_id)
    LEFT JOIN scroll_ids_tbl
      USING (scroll_update_id)
    LEFT JOIN scaled_applied_delta_result
      USING (scroll_update_id)
    WHERE internal_scaled_original_delta.offset_y IS NOT NULL
  )
SELECT
  scroll_update_ids,
  MAX(ts) AS ts,
  SUM(scaled_applied_delta_y) AS applied_delta_y
FROM deltas
GROUP BY scroll_update_ids
ORDER BY ts;
