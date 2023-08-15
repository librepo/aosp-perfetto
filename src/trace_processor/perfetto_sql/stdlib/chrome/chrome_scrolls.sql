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

-- Defines slices for all of the individual scrolls in a trace based on the
-- LatencyInfo-based scroll definition.
--
-- @column id            The unique identifier of the scroll.
-- @column ts            The start timestamp of the scroll.
-- @column dur           The duration of the scroll.
--
-- NOTE: this view of top level scrolls is based on the LatencyInfo definition
-- of a scroll, which differs subtly from the definition based on
-- EventLatencies.
-- TODO(b/278684408): add support for tracking scrolls across multiple Chrome/
-- WebView instances. Currently gesture_scroll_id unique within an instance, but
-- is not unique across multiple instances. Switching to an EventLatency based
-- definition of scrolls should resolve this.
CREATE PERFETTO TABLE chrome_scrolls AS
WITH all_scrolls AS (
  SELECT
    name,
    ts,
    dur,
    extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') AS scroll_id
  FROM slice
  WHERE name GLOB 'InputLatency::GestureScroll*'
  AND extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') IS NOT NULL
),
scroll_starts AS (
  SELECT
    scroll_id,
    MIN(ts) AS scroll_start_ts
  FROM all_scrolls
  WHERE name = 'InputLatency::GestureScrollBegin'
  GROUP BY scroll_id
), scroll_ends AS (
  SELECT
    scroll_id,
    MIN(ts) AS scroll_end_ts
  FROM all_scrolls
  WHERE name = 'InputLatency::GestureScrollEnd'
  GROUP BY scroll_id
)
SELECT
  sa.scroll_id AS id,
  MIN(ts) AS ts,
  CAST(MAX(ts + dur) - MIN(ts) AS INT) AS dur,
  ss.scroll_start_ts AS scroll_start_ts,
  se.scroll_end_ts AS scroll_end_ts
FROM all_scrolls sa
  LEFT JOIN scroll_starts ss ON
    sa.scroll_id = ss.scroll_id
  LEFT JOIN scroll_ends se ON
    sa.scroll_id = se.scroll_id
GROUP BY sa.scroll_id;

-- Defines slices for all of scrolls intervals in a trace based on the scroll
-- definition in chrome_scrolls. Note that scrolls may overlap (particularly in
-- cases of jank/broken traces, etc); so scrolling intervals are not exactly the
-- same as individual scrolls.
--
-- @column id            The unique identifier of the scroll interval. This may
--                       span multiple scrolls if they overlap.
-- @column ts            The start timestamp of the scroll interval.
-- @column dur           The duration of the scroll interval.
CREATE VIEW chrome_scrolling_intervals AS
WITH all_scrolls AS (
  SELECT
    id AS scroll_id,
    s.ts AS start_ts,
    s.ts + s.dur AS end_ts
  FROM chrome_scrolls s),
ordered_end_ts AS (
  SELECT
    *,
    MAX(end_ts) OVER (ORDER BY start_ts) AS max_end_ts_so_far
  FROM all_scrolls),
range_starts AS (
  SELECT
    *,
    CASE
      WHEN start_ts <= 1 + LAG(max_end_ts_so_far) OVER (ORDER BY start_ts) THEN 0
      ELSE 1
    END AS range_start
  FROM ordered_end_ts),
range_groups AS (
  SELECT
    *,
    SUM(range_start) OVER (ORDER BY start_ts) AS range_group
  FROM range_starts)
SELECT
  range_group AS id,
  GROUP_CONCAT(scroll_id) AS scroll_ids,
  MIN(start_ts) AS ts,
  MAX(end_ts) - MIN(start_ts) AS dur
FROM range_groups
GROUP BY range_group;

--
-- Scrolling delta metrics
--

-- Collect all the non-coalesced GestureScrollUpdate events (these correspond
-- with input EventLatency slices). This is used as the source of truth for
-- scrolling update events. We want to associated scrolling offsets with events
-- stored in this view.
CREATE VIEW internal_scroll_event_latency AS
SELECT
  slice_id,
  EXTRACT_ARG(arg_set_id, 'chrome_latency_info.trace_id') AS scroll_update_id,
  ts,
  ts + dur AS presentation_ts
FROM slice
WHERE name = "InputLatency::GestureScrollUpdate" AND
  EXTRACT_ARG(arg_set_id, 'chrome_latency_info.is_coalesced') = False;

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
-- @column is_coalesced              Whether this input event was coalesced.
CREATE TABLE chrome_user_scroll_deltas AS
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y,
  FALSE AS is_coalesced
FROM internal_scroll_event_latency
INNER JOIN internal_scaled_original_delta
  USING (scroll_update_id)
WHERE offset_y IS NOT NULL
UNION
SELECT
  slice_id,
  scroll_update_id,
  ts,
  offset_y,
  is_coalesced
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
-- @column presentation_ts           Timestamp the frame was presented.
-- @column applied_delta_y           The scrolling delta as processed by Chrome.
CREATE TABLE chrome_applied_scroll_deltas AS
WITH
  presented_frame_information AS (
    SELECT
      scroll_update_id_args.scroll_update_id,
      scroll_update_id_args.scroll_update_ids,
      EXTRACT_ARG(slices.arg_set_id, 'scroll_deltas.event_count_in_gpu_frame')
        AS event_count_in_gpu_frame,
      EXTRACT_ARG(slices.arg_set_id, 'scroll_deltas.original_delta_in_gpu_frame_y')
        AS scaled_aggregated_original_delta_y_in_gpu_frame,
      EXTRACT_ARG(slices.arg_set_id, 'scroll_deltas.predicted_delta_in_gpu_frame_y')
        AS scaled_aggregated_predicted_delta_y_in_gpu_frame,
      segregated_original_deltas_args.segregated_original_deltas
        AS scaled_segregated_original_deltas_y_in_gpu_frame,
      segregated_predicted_deltas_args.segregated_predicted_deltas
        AS scaled_segregated_predicted_deltas_y_in_gpu_frame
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
    LEFT JOIN
      (
        SELECT
          arg_set_id,
          group_concat(real_value, ', ') AS segregated_original_deltas
        FROM args
        WHERE flat_key LIKE 'scroll_deltas.segregated_original_deltas_in_gpu_frame_y'
        GROUP BY arg_set_id
      ) AS segregated_original_deltas_args
      USING (arg_set_id)
    LEFT JOIN
      (
        SELECT
          arg_set_id,
          group_concat(real_value, ', ') AS segregated_predicted_deltas
        FROM args
        WHERE flat_key LIKE 'scroll_deltas.segregated_predicted_deltas_in_gpu_frame_y'
        GROUP BY arg_set_id
      ) AS segregated_predicted_deltas_args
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
        OVER (ORDER BY internal_scroll_event_latency.slice_id) AS scaled_applied_delta_y
    FROM internal_scroll_event_latency
    LEFT JOIN internal_scaled_original_delta
      USING (scroll_update_id)
    LEFT JOIN internal_scaled_coalesced_delta
      USING (scroll_update_id)
    LEFT JOIN presented_frame_information
      USING (scroll_update_id)
    LEFT JOIN scaled_applied_delta_result
      USING (scroll_update_id)
    WHERE internal_scaled_original_delta.offset_y IS NOT NULL
  )
SELECT
  scroll_update_ids,
  MAX(ts) AS ts,
  MAX(presentation_ts) AS presentation_ts,
  SUM(scaled_applied_delta_y) AS applied_delta_y
FROM deltas
GROUP BY scroll_update_ids
ORDER BY ts;
