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

INCLUDE PERFETTO MODULE chrome.scroll_jank.scroll_jank_v3;

-- Non-coalesced scroll update events and their timestamps.
CREATE VIEW internal_non_coalesced_scrolls AS
SELECT
  id AS slice_id,
  scroll_update_id,
  ts
FROM chrome_gesture_scroll_updates
WHERE is_coalesced = False;

-- All (coalesced and uncoalesced) scrolling offsets and their associated scroll
-- ids. These are the scrolling offsets used for both user and applied offset
-- calculations.
CREATE VIEW internal_original_offsets AS
SELECT
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.original_delta_y') AS offset_y,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.original_delta_y') IS NOT NULL AS is_coalesced
FROM slice
WHERE name = "TranslateAndScaleWebInputEvent";

-- All coalesced input events, including timestamp and the specific scroll
-- update id. This is to filter for coalesced offsets.
CREATE VIEW internal_coalesced_scroll_updates AS
SELECT
  slice_id,
  ts,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.coalesced_to_trace_id') AS coalesced_to_scroll_update_id,
  EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id
FROM slice
WHERE name = "WebCoalescedInputEvent::CoalesceWith" AND
  coalesced_to_scroll_update_id IS NOT NULL;

-- Combined scroll updates with offsets and coalesced metadata.
CREATE VIEW internal_scaled_coalesced_offset AS
SELECT
  slice_id,
  internal_coalesced_scroll_updates.coalesced_to_scroll_update_id AS scroll_update_id,
  ts,
  internal_original_offsets.offset_y AS offset_y,
  TRUE AS is_coalesced
FROM internal_coalesced_scroll_updates
LEFT JOIN internal_original_offsets
  USING (scroll_update_id);

-- Scrolling offsets for all user input events, which were converted to a scroll
-- event. This includes both scroll events which were ultimately presented, as
-- well as scroll events which were coalesced.
--
-- @column slice_id                  Id of the associated scroll slice
-- @column scroll_update_id          Trace Id associated with the scroll.
-- @column ts                        Timestamp the of the scroll input event.
-- @column offset_y                  The scrolling offset in pixel position as
--                                   produced by the user.
CREATE PERFETTO TABLE chrome_scroll_input_offsets AS
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y
FROM internal_non_coalesced_scrolls
INNER JOIN internal_original_offsets
  USING (scroll_update_id)
WHERE offset_y IS NOT NULL
UNION
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y
FROM internal_scaled_coalesced_offset
WHERE offset_y IS NOT NULL
ORDER BY scroll_update_id, ts;

-- The scrolling offsets for the actual (applied) scroll events. These are not
-- necessarily inclusive of all user scroll events, rather those scroll events
-- that are actually processed.
--
-- @column id                        The arg set id associated with the input
--                                   events, as multiple may occur at the same
--                                   time. Can be used to find all of the scroll
--                                   update ids occurring at the same time.
-- @column ts                        Presentation timestamp.
-- @column applied_offset_y          The scrolling delta as processed by Chrome.
CREATE PERFETTO TABLE chrome_presented_scroll_offsets AS
WITH
  --
  scroll_ids_tbl AS (
    SELECT
      scroll_update_id_args.scroll_update_id,
      scroll_update_id_args.arg_set_id
    FROM slice
    LEFT JOIN
      (
        SELECT
          arg_set_id,
          int_value AS scroll_update_id
        FROM args
        WHERE flat_key GLOB 'scroll_deltas.trace_ids_in_gpu_frame*'
      ) AS scroll_update_id_args
      USING (arg_set_id)
    WHERE slice.name = 'PresentedFrameInformation'
  ),
  scaled_applied_delta_result AS (
    SELECT
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.trace_id') AS scroll_update_id,
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.provided_to_compositor_delta_y')
        AS scaled_provided_to_compositor_delta_y,
      EXTRACT_ARG(arg_set_id, 'scroll_deltas.visual_offset_y') AS scaled_visual_offset
    FROM slice
    WHERE name = 'InputHandlerProxy::HandleGestureScrollUpdate_Result'
  ),
  deltas AS (
    SELECT
      *,
      scaled_visual_offset - LAG(scaled_visual_offset)
        OVER (ORDER BY internal_non_coalesced_scrolls.slice_id) AS scaled_applied_offset_y
    FROM internal_non_coalesced_scrolls
    -- Select only those offsets that correspond to processed inputs for a
    -- specific scroll update id.
    LEFT JOIN internal_original_offsets
      USING (scroll_update_id)
    -- To obtain the timestamp that the events were coalesced.
    LEFT JOIN internal_scaled_coalesced_offset
      USING (scroll_update_id)
    -- To obtain the arg_set_id so that this can be joined to individual
    -- offset events. Multiple may correspond with the same arg_set_id/slice.
    LEFT JOIN scroll_ids_tbl
      USING (scroll_update_id)
    -- The offsets.
    LEFT JOIN scaled_applied_delta_result
      USING (scroll_update_id)
    WHERE internal_original_offsets.offset_y IS NOT NULL
  )
SELECT
  arg_set_id AS id,
  MAX(ts) AS ts,
  SUM(scaled_applied_offset_y) AS applied_offset_y
FROM deltas
GROUP BY arg_set_id
ORDER BY ts;
