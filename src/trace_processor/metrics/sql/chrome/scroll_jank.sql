--
-- Copyright 2020 The Android Open Source Project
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
-- A collection of metrics related to GestureScrollUpdate events.
--
-- We define a GestureScrollUpdate to be janky if comparing forwards or
-- backwards (ignoring coalesced updates) a given GestureScrollUpdate exceeds
-- the duration of its predecessor or successor by 50% of a vsync interval
-- (defaulted to 60 FPS).
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.

SELECT RUN_METRIC(
    'chrome/gesture_jank.sql',
    'prefix', 'scroll',
    'gesture_start', 'GestureScrollBegin',
    'gesture_update', 'GestureScrollUpdate',
    'gesture_end', 'GestureScrollEnd',
    'id_field', 'gesture_scroll_id',
    'proto_name', 'ScrollJank') AS suppress_query_output;

SELECT RUN_METRIC('chrome/chrome_tasks.sql') AS suppress_query_output;

-- Select all ScrollGestureUpdates which were showed to the user (== not coalesced).
-- As filtering all slices on name has non-trivial cost and SGU slices are a small fraction
-- of total, cache the results in a table.
DROP TABLE IF EXISTS non_coalesed_gesture_scroll_updates;
CREATE TABLE non_coalesed_gesture_scroll_updates AS
SELECT
  EXTRACT_ARG(arg_set_id, "chrome_latency_info.trace_id") as trace_id,
  *
FROM slice s
WHERE
  name="InputLatency::GestureScrollUpdate"
  AND EXTRACT_ARG(arg_set_id, "chrome_latency_info.is_coalesced")=0
ORDER BY id;

-- Select all EventLatencies corresponding to the scroll updates shown to the user. 
-- As filtering all slices on name has non-trivial cost and event latency slices are a small fraction
-- of total, cache the results in a table.
DROP TABLE IF EXISTS scroll_update_event_latency;
CREATE TABLE scroll_update_event_latency AS
SELECT
   EXTRACT_ARG(arg_set_id, "event_latency.event_type") AS event_type,
   *
FROM slice s
WHERE
  name="EventLatency"
  AND EXTRACT_ARG(arg_set_id, "event_latency.event_type") in ("FIRST_GESTURE_SCROLL_UPDATE", "GESTURE_SCROLL_UPDATE", "INERTIAL_GESTURE_SCROLL_UPDATE")
  AND (SELECT count() FROM descendant_slice(s.id) WHERE name glob '*ToTermination')=0
ORDER BY id;

DROP VIEW IF EXISTS matching_gsu_and_el;
CREATE VIEW matching_gsu_and_el AS
SELECT
  s1.id as gesture_scroll_update_id,
  s2.id as event_latency_id
FROM non_coalesed_gesture_scroll_updates s1
LEFT OUTER JOIN scroll_update_event_latency s2 on s1.ts=s2.ts;

-- Compute next and previous scroll updates. For now - without accounting for FIRST_GESTURE_SCROLL_UPDATE.
DROP VIEW IF EXISTS scroll_update_event_latency_with_next_and_prev_raw;
CREATE VIEW scroll_update_event_latency_with_next_and_prev_raw AS
SELECT
    LEAD(s.id, 1, NULL) OVER (order by s.ts) as next_id,
    LEAD(s.id, -1, NULL) OVER (order by s.ts) as prev_id,
    s.id,
    s.event_type
FROM scroll_update_event_latency s
ORDER BY id;

-- And now break the scroll gestures based on FIRST_GESTURE_SCROLL_UPDATE event.
DROP VIEW IF EXISTS scroll_update_event_latency_with_next_and_prev;
CREATE VIEW scroll_update_event_latency_with_next_and_prev AS
SELECT
    s.id,
    CASE WHEN s.event_type="FIRST_GESTURE_SCROLL_UPDATE" THEN NULL ELSE s.prev_id END as prev_id,
    CASE WHEN s_next.event_type="FIRST_GESTURE_SCROLL_UPDATE" THEN NULL ELSE s.next_id END as next_id
FROM scroll_update_event_latency_with_next_and_prev_raw s
LEFT JOIN scroll_update_event_latency_with_next_and_prev_raw s_next ON s.next_id=s_next.id
ORDER BY s.id;

-- Compute the length of the corresponding GestureScrollUpdate based on the events in the EventLatency.
DROP VIEW IF EXISTS scroll_update_event_latency_old_style_dur;
CREATE VIEW scroll_update_event_latency_old_style_dur AS
WITH with_timestamp AS (
  SELECT
   (select s2.ts 
    from descendant_slice(s.id) s2
    where name="SwapEndToPresentationCompositorFrame") as old_style_end_ts,
   *
  FROM scroll_update_event_latency s
)
SELECT
  s.id, IFNULL(old_style_end_ts, s.ts + s.dur) - s.ts as old_style_dur
FROM with_timestamp s;

-- Select all chrome tasks which belong to the browser ui thread into a separate table to speed up future computations.
DROP TABLE IF EXISTS chrome_browser_ui_thread_tasks;
CREATE TABLE chrome_browser_ui_thread_tasks AS
SELECT *
FROM chrome_tasks
WHERE thread_name="CrBrowserMain"
ORDER BY id;

-- Select all LatencyInfo slices which belong to the browser ui thread into a separate table to speed up future computations;
DROP TABLE IF EXISTS chrome_browser_ui_thread_latency_info_slices;
CREATE TABLE chrome_browser_ui_thread_latency_info_slices AS
SELECT s.*
FROM thread_slice s
JOIN thread_track tt ON s.track_id=tt.id
JOIN thread t USING (utid)
WHERE t.name="CrBrowserMain" and s.name="LatencyInfo.Flow"
ORDER BY id;

-- Compute the name of the task which is responsible for Browser UI thread processing of the scroll event.
-- Cache the results here as well as the cost might be non-trivial.
DROP VIEW IF EXISTS gesture_scroll_update_handled_by_the_browser_ui_thread;
CREATE VIEW gesture_scroll_update_handled_by_the_browser_ui_thread AS 
WITH 
-- First, select the first latency info component for the given thread id which belongs to the browser UI thread.
browser_ui_thread_latency_info_first AS (
  SELECT s.id as gesture_scroll_update_slice_id, MIN(s2.id) as handled_by_browser_ui_thread_latency_info_slice_id
  FROM non_coalesed_gesture_scroll_updates s
  LEFT JOIN chrome_browser_ui_thread_latency_info_slices s2 ON EXTRACT_ARG(s2.arg_set_id, "chrome_latency_info.trace_id")=s.trace_id
  GROUP by gesture_scroll_update_slice_id
  ORDER BY gesture_scroll_update_slice_id
),
-- Then select the top-most ancestor which is also a chrome-top-level task.
browser_ui_thread_task AS (
  SELECT 
    s.gesture_scroll_update_slice_id,
    s.handled_by_browser_ui_thread_latency_info_slice_id,
    s3.id AS browser_ui_thread_task_slice_id,
    s3.full_name AS browser_ui_thread_task_name
  FROM browser_ui_thread_latency_info_first s
  JOIN ancestor_slice(handled_by_browser_ui_thread_latency_info_slice_id) s2
  JOIN chrome_browser_ui_thread_tasks s3 ON s3.id=s2.id
  ORDER BY s.gesture_scroll_update_slice_id
)
SELECT *
FROM browser_ui_thread_task
ORDER BY gesture_scroll_update_slice_id;

-- Select raw EventLatency components. We'll do some processing on them to break down GenerationToRendererCompositor further.
DROP VIEW IF EXISTS scroll_update_event_latency_components_raw;
CREATE VIEW scroll_update_event_latency_components_raw AS
SELECT
  s.id as event_latency_id,
  s2.id as component_id,
  s2.ts as component_ts,
  s2.name as component_name,
  s2.dur as component_dur
FROM scroll_update_event_latency s
LEFT JOIN descendant_slice(s.id) s2
WHERE s2.depth=1
ORDER BY s.id, s2.id;

-- gtrc == GenerationToRendererCompositor
-- Cache the results in a table as the cost is non-trivial.
DROP TABLE IF EXISTS scroll_update_event_latency_components;
CREATE TABLE scroll_update_event_latency_components AS
WITH 
gtrc AS (
  SELECT 
     s.event_latency_id,
     s2.gesture_scroll_update_id,
     component_name,
     component_id,
     component_ts,
     component_dur,
     s4.ts as browser_ui_thread_task_ts,
     s4.dur as browser_ui_thread_task_dur
  FROM scroll_update_event_latency_components_raw s
  LEFT JOIN matching_gsu_and_el s2 USING (event_latency_id)
  LEFT JOIN gesture_scroll_update_handled_by_the_browser_ui_thread s3 ON s3.gesture_scroll_update_slice_id=s2.gesture_scroll_update_id 
  LEFT JOIN slice s4 ON s3.browser_ui_thread_task_slice_id=s4.id
  WHERE component_name="GenerationToRendererCompositor"
),
gtrc_has_ui_thread_task AS (
  SELECT *
  FROM gtrc
  WHERE browser_ui_thread_task_ts is not NULL
),
gtrc_components AS (
  -- Select time from generation to handling by the browser ui thread as the first component.
  SELECT
    event_latency_id,
    "GenerationToBrowserUIThread" as component_name,
    browser_ui_thread_task_ts - component_ts as component_dur,
    component_id * 10 as component_sort_key
  FROM gtrc_has_ui_thread_task
 UNION
  -- Second component is the time it took for the browser ui thread to handle the task.
  -- TODO(altimin): Technically, we probably want the end of the latency info here rather than the task.
  SELECT
    event_latency_id,
    "BrowserUIThreadProcessing" as component_name,
    browser_ui_thread_task_dur as component_dur,
    component_id * 10 + 1 as component_sort_key
  FROM gtrc_has_ui_thread_task
 UNION
  -- Third component is the delta between the end of the browser ui thread task to the end of the "GenerationToRendererCompositor" event.
  SELECT
    event_latency_id,
    "BrowserUIThreadToRendererCompositor" as component_name,
    component_ts + component_dur - (browser_ui_thread_task_ts + browser_ui_thread_task_dur) as component_dur,
    component_id * 10 + 2 as component_sort_key
  FROM gtrc_has_ui_thread_task
 UNION
  -- And add the components which do not have a corresponding browser task.
  -- This usually happens because renderer process (containing the EventLatency slice) has more information than the browser process.
  -- However, the ScrollGestureUpdate event is in the browser process, so the final report probably won't contain this data.
  SELECT
    event_latency_id,
    component_name,
    component_dur,
    component_id * 10 as component_sort_key
  FROM gtrc
  WHERE browser_ui_thread_task_ts is NULL 
),
-- Merge the potentially-broken-down "GenerationToRendererCompositor" component with the rest.
-- We also include the sort key based on the component id plus the lower-digit for ordering the breakdowns of the GenerationToRendererCompositor.
all_components_not_sorted AS (
  SELECT * FROM gtrc_components
 UNION
  SELECT
   event_latency_id,
   component_name,
   component_dur,
   component_id * 10 as component_sort_key
  FROM scroll_update_event_latency_components_raw
  WHERE component_name != "GenerationToRendererCompositor"
)
SELECT 
  event_latency_id,
  component_name,
  component_dur,
  component_sort_key
FROM all_components_not_sorted
ORDER BY event_latency_id, component_sort_key;

-- Group all component latencies into a JSON object. Durations are in ms.
DROP VIEW IF EXISTS scroll_update_event_latency_components_json;
CREATE VIEW scroll_update_event_latency_components_json AS
SELECT
  s.event_latency_id as id,
  json_group_object(s.component_name, printf('%.3f', s.component_dur / 1e6)) as components
FROM scroll_update_event_latency_components s
GROUP BY id;

-- Compute deltas between the components for the current event latency and the previous one.
-- Note: if the previous component is missing, we consider its duration to be zero.
DROP VIEW IF EXISTS scroll_update_event_latency_components_diff_with_prev;
CREATE VIEW scroll_update_event_latency_components_diff_with_prev AS
SELECT
  s.id as event_latency_id,
  s.next_id as next_event_latency_id,
  s.prev_id as prev_event_latency_id,
  c_cur.component_name,
  c_cur.component_dur-(CASE WHEN c_prev.event_latency_id IS NOT NULL THEN IFNULL(c_prev.component_dur, 0) ELSE NULL END) as component_dur_delta
FROM scroll_update_event_latency_with_next_and_prev s
LEFT JOIN scroll_update_event_latency_components c_cur ON s.id=c_cur.event_latency_id
LEFT JOIN scroll_update_event_latency_components c_prev ON s.prev_id=c_prev.event_latency_id AND c_cur.component_name=c_prev.component_name
ORDER BY s.id, c_cur.component_sort_key;

-- Now merge this data with itself to compute the diff with the next component values.
-- Note that the sign of the duration difference matters, so to compute the difference between the current as the next, we take the diff between next and current and invert it.
DROP VIEW IF EXISTS scroll_update_event_latency_components_diff_list;
CREATE VIEW scroll_update_event_latency_components_diff_list AS
  WITH not_sorted AS
    (SELECT
      s1.event_latency_id,
      "prev_" || s1.component_name as component_name,
      s1.component_dur_delta as component_dur_delta
    FROM scroll_update_event_latency_components_diff_with_prev s1
    UNION
    SELECT
      s2.prev_event_latency_id AS event_latency_id,
      "next_" || s2.component_name as component_name,
      -s2.component_dur_delta as component_dur_delta
    FROM scroll_update_event_latency_components_diff_with_prev s2
    WHERE s2.prev_event_latency_id IS NOT NULL)
SELECT *
FROM not_sorted
ORDER BY event_latency_id, component_name;

-- Group the component diffs into a JSON object.
DROP VIEW IF EXISTS scroll_update_event_latency_components_diffs_json;
CREATE VIEW scroll_update_event_latency_components_diffs_json AS
WITH sorted_by_component_duration AS (SELECT * from scroll_update_event_latency_components_diff_list ORDER BY component_dur_delta DESC)
SELECT
  s.event_latency_id as id,
  json_group_object(component_name, printf('%.3f', component_dur_delta / 1e6)) as component_dur_diffs
FROM sorted_by_component_duration s
WHERE component_dur_delta is not NULL
GROUP by id
ORDER BY id;

-- Select top latency component.
DROP VIEW IF EXISTS scroll_update_event_latency_top_component;
CREATE VIEW scroll_update_event_latency_top_component AS
WITH components_ranked AS (
  SELECT
    row_number() over (partition by s.event_latency_id order by s.component_dur_delta desc) as component_rank,
    *
  from scroll_update_event_latency_components_diff_list s)
SELECT
  s.event_latency_id as id,
  component_name as top_component_name_with_prefix,
	REPLACE(REPLACE(component_name, "prev_", ""), "next_", "") as top_component_name,
  component_dur_delta as top_component_dur_delta
FROM components_ranked s
WHERE component_rank=1
ORDER BY id;

DROP VIEW IF EXISTS scroll_jank_data;
CREATE VIEW scroll_jank_data AS 
SELECT
  s4.ts,
  s4.dur,
  s9.event_type,
	-- TODO(altimin): We probably should break this down and consider multiple root causes.
	-- Rough idea: 
  -- 1. Figure out whether we have janked due to a difference with the prev or the next task.
  -- 2. Select all components with that prefix and with delta > 1ms
  -- 3. Attribute scroll jank proprotionally to these components.
  (CASE 
     WHEN jank_budget > top_component_dur_delta OR top_component_dur_delta < 1e6
       THEN 'Unknown'
		 WHEN top_component_name IN ("GenerationToBrowserUIThread", "BrowserUIThreadProcessing")
       THEN top_component_name || ' ui_thread_task=' || browser_ui_thread_task_name  
     ELSE top_component_name
  END) as root_cause,
  s4.jank,
  s4.jank_budget,
  s5.top_component_name,
  s5.top_component_name_with_prefix,
  s5.top_component_dur_delta,
  s.event_latency_id as event_latency_slice_id,
  s8.handled_by_browser_ui_thread_latency_info_slice_id,
  s8.browser_ui_thread_task_slice_id,
  s8.browser_ui_thread_task_name,
  s2.trace_id as latency_info_trace_id,
  s6.components,
  s7.component_dur_diffs
FROM matching_gsu_and_el s
LEFT JOIN non_coalesed_gesture_scroll_updates s2 ON s.gesture_scroll_update_id=s2.id
LEFT JOIN scroll_update_event_latency_old_style_dur s3 ON s.event_latency_id=s3.id
LEFT JOIN scroll_jank s4 ON s4.id=s.gesture_scroll_update_id
LEFT JOIN scroll_update_event_latency_top_component s5 ON s5.id=s.event_latency_id
LEFT JOIN scroll_update_event_latency_components_json s6 ON s6.id=s.event_latency_id
LEFT JOIN scroll_update_event_latency_components_diffs_json s7 on s7.id=s.event_latency_id
LEFT JOIN gesture_scroll_update_handled_by_the_browser_ui_thread s8 on s8.gesture_scroll_update_slice_id=s.gesture_scroll_update_id
LEFT JOIN scroll_update_event_latency s9 on s9.id=s.event_latency_id;

DROP VIEW IF EXISTS scroll_jank_event;
CREATE VIEW scroll_jank_event AS
SELECT
  'slice' as track_type,
  'Scroll updates' as track_name,
  ts,
  dur,
  CASE jank
    WHEN 0 THEN 'Scroll update (non-janky)'
    WHEN 1 THEN 'Scroll update (janky)'
  END as slice_name,
  'Scroll Jank' as group_name,
  (row_number() over (order by ts) - 1) as depth,
  json_object(
     'event_type', event_type,
     'jank_budget', printf('%.3f', jank_budget / 1e6),
     'root_cause', root_cause,
     'top_component_name', top_component_name_with_prefix,
     'top_component_dur_delta', printf('%.3f', top_component_dur_delta / 1e6),
     'event_latency_slice_id', event_latency_slice_id,
     'handled_by_browser_ui_thread_latency_info_slice_id', printf('%d', handled_by_browser_ui_thread_latency_info_slice_id),
     'handled_by_browser_ui_thread_task', browser_ui_thread_task_slice_id || ' ' || browser_ui_thread_task_name,
     'latency_info_trace_id', printf('%d', latency_info_trace_id),
     'components', json(components),
     'component_dur_diffs', json(component_dur_diffs)
  ) as args
FROM scroll_jank_data;

-- TODO(b/200149773): Remove this once chrometto no longer depends on it.
DROP VIEW IF EXISTS gesture_scroll_update;
CREATE VIEW gesture_scroll_update AS SELECT * FROM gesture_scroll_id_update;
