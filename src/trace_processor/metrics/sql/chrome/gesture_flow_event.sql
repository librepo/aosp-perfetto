--
-- Copyright 2021 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the 'License');
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an 'AS IS' BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.
--
-- While handling a InputLatency::{{gesture_update}} event a sequence of Flows
-- define the critical path from Beginning to End. This metric breaks down the
-- flows for the same InputLatency::{{gesture_update}} event.
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.

-- Provides the {{prefix}}_jank table which gives us all the {{gesture_update}}
-- events we care about and labels them janky or not.
SELECT RUN_METRIC('chrome/{{prefix}}_jank.sql');

-- We get all latency_info that have valid trace_ids, And we make a synthetic
-- one for the beginning of each {{gesture_update}} event so we can track the
-- time between receiving the input and being converted into a gesture.
--
-- flows with a trace_id of -1 are incomplete and are difficult to reason about
-- (especially if {{gesture_update}} flows end up getting -1). so ignore them
-- for this table.
DROP VIEW IF EXISTS {{prefix}}_latency_info_flow_step_and_ancestors;
CREATE VIEW {{prefix}}_latency_info_flow_step_and_ancestors AS
  SELECT
    *
  FROM (
    SELECT
      slice.name,
      slice.id,
      slice.ts,
      slice.dur,
      slice.track_id,
      EXTRACT_ARG(slice.arg_set_id, 'chrome_latency_info.trace_id') AS trace_id,
      EXTRACT_ARG(slice.arg_set_id, 'chrome_latency_info.step') AS step,
      COALESCE(ancestor_zero.name, slice.name) AS ancestor_name_zero,
      COALESCE(ancestor_zero.id, slice.id) AS ancestor_id_zero,
      COALESCE(ancestor_zero.ts, slice.ts) AS ancestor_ts_zero,
      COALESCE(ancestor_zero.dur, slice.dur) AS ancestor_dur_zero,
      COALESCE(ancestor_one.name, slice.name) AS ancestor_name_one,
      COALESCE(ancestor_one.id, slice.id) AS ancestor_id_one,
      COALESCE(ancestor_one.ts, slice.ts) AS ancestor_ts_one,
      COALESCE(ancestor_one.dur, slice.dur) AS ancestor_dur_one
    FROM
      slice LEFT JOIN
      ancestor_slice(slice.id) AS ancestor_zero
          ON ancestor_zero.depth = 0 LEFT JOIN
      ancestor_slice(slice.id) AS ancestor_one ON ancestor_one.depth = 1
    WHERE
      slice.name = 'LatencyInfo.Flow' AND
      EXTRACT_ARG(slice.arg_set_id, 'chrome_latency_info.trace_id') != -1
  ) flow JOIN (
      SELECT
        id AS gesture_slice_id,
        ts AS gesture_ts,
        dur AS {{prefix}}_dur,
        track_id AS gesture_track_id,
        trace_id AS {{prefix}}_trace_id,
        jank,
        {{id_field}},
        avg_vsync_interval
      FROM {{prefix}}_jank
  ) gesture ON
    flow.trace_id = gesture.{{prefix}}_trace_id
  UNION ALL
  SELECT
    'InputLatency::{{gesture_update}}' AS name,
    id,
    ts,
    dur,
    track_id,
    trace_id,
    'AsyncBegin' AS step,
    'InputLatency::{{gesture_update}}' AS ancestor_name_zero,
    id AS ancestor_id_zero,
    ts AS ancestor_ts_zero,
    0 AS ancestor_dur_zero,
    'InputLatency::{{gesture_update}}' AS ancestor_name_one,
    id AS ancestor_id_one,
    ts AS ancestor_ts_one,
    0 AS ancestor_dur_one,
    id AS gesture_slice_id,
    ts AS gesture_ts,
    dur AS {{prefix}}_dur,
    track_id AS gesture_track_id,
    trace_id AS {{prefix}}_trace_id,
    jank,
    {{id_field}},
    avg_vsync_interval
  FROM {{prefix}}_jank
  ORDER BY {{id_field}} ASC, trace_id ASC, ts ASC;

-- See b/184134310, but "ThreadController active" spans multiple tasks and when
-- the top level parent is this event we should use the second event instead.
--
-- TODO(nuskos): Switch this and the previous flow to use the ANCESTOR_ID
-- function defined below for improved readability.
DROP VIEW IF EXISTS {{prefix}}_latency_info_flow_step;
CREATE VIEW {{prefix}}_latency_info_flow_step AS
  SELECT
    *,
    CASE WHEN ancestor_name_zero != "ThreadController active" THEN
      ancestor_name_zero ELSE ancestor_name_one END AS ancestor_name,
    CASE WHEN ancestor_name_zero != "ThreadController active" THEN
      ancestor_id_zero ELSE ancestor_id_one END AS ancestor_id,
    CASE WHEN ancestor_name_zero != "ThreadController active" THEN
      ancestor_ts_zero ELSE ancestor_ts_one END AS maybe_ancestor_ts,
    CASE WHEN ancestor_name_zero != "ThreadController active" THEN
      ancestor_dur_zero ELSE ancestor_dur_one END AS ancestor_dur
  FROM {{prefix}}_latency_info_flow_step_and_ancestors;


SELECT CREATE_FUNCTION(
  -- Given an ID returns the ID of the "toplevel" RunTask, this handles the
  -- complicated fact that "ThreadController active" is sometimes the top but
  -- doesn't represent a single tast unit.
  "ANCESTOR_ID(id LONG)",
  -- The ID of the ancestor.
  "LONG",
  -- If ThreadControl active is the top level (depth 0) slice we return the one
  -- under it, otherwise we return the slice with depth 0.
  'SELECT
     CASE WHEN ancestor_zero.name = "ThreadController active" THEN
       ancestor_one.id
     ELSE
       ancestor_zero.id
     END
   FROM
     (
      SELECT * FROM ancestor_slice($id) WHERE depth = 0
     ) as ancestor_zero LEFT JOIN
     (
      SELECT * FROM ancestor_slice($id) WHERE depth = 1
     ) as ancestor_one ON
         ancestor_one.parent_stack_id = ancestor_zero.stack_id
  ');

SELECT CREATE_FUNCTION(
  -- Given a particular slice that has a flow event, take one step back along
  -- the flow and gets the ancestor id as defined by the ANCESTOR_ID function.
  'PREV_FLOW_ANCESTOR_ID(id LONG)',
  -- The ANCESTOR_ID of the slice directly connected by a flow to the slice
  -- defined by $id.
  'LONG',
  -- Just use available flow event functions and ANCESTOR_ID to grab the event.
  'SELECT
     ANCESTOR_ID(flow.slice_out) as prev_flow_ancestor_id
   FROM (
     SELECT
       slice_out
     FROM DIRECTLY_CONNECTED_FLOW($id)
     WHERE slice_in = $id
   ) as flow');

SELECT CREATE_FUNCTION(
  -- When a TouchMove generates a scroll event it must first be ACK'd on the
  -- browser main thread. This finds this event given the ANCESTOR_ID of the
  -- start of the scroll (first LatencyInfo.flow). NULL if non-exists (for
  -- example flings or not scrolls).
  'GET_TOUCH_LATENCYINFO_FLOW_SLICE(id LONG, ts LONG)',
  -- The slice ID of the END LatencyInfo.Flow for the TouchMove.
  'LONG',
  -- From the ancestor of the first scroll LatencyInfo.Flow we descend down to
  -- the ProcessTouchAck, and find the first LatencyInfo.flow. This will be the
  -- earliest TouchMove being ACK'd.
  'SELECT
     COALESCE(MAX(further_descendant.id), mojom_descendant.id)
   FROM
     descendant_slice($id) as descendant LEFT JOIN
     descendant_slice($id) as further_descendant ON
        descendant.stack_id = further_descendant.parent_stack_id AND
        further_descendant.name = "LatencyInfo.Flow" AND
        further_descendant.ts < $ts LEFT JOIN
     descendant_slice($id) as mojom_descendant ON
        mojom_descendant.name = "Connector::DispatchMessage"
   WHERE
     descendant.name = "PassthroughTouchEventQueue::ProcessTouchAck" OR
     descendant.name = "PassthroughTouchEventQueue::QueueEvent"
  ');


SELECT CREATE_FUNCTION(
  -- When the GPU process VSync generates a frame with a fling, it sends a mojo
  -- message which will then post the BeginMainFrame where the scroll starts.
  -- We count this mojo message arriving on the browser main thread as being the
  -- moment the browser receives the touch event for the purposes of computing
  -- delay.
  'GET_FLING_ON_BROWSER(id LONG)',
  -- The slice ID of the mojo interface which has a flow event to when it was
  -- sent.
  'LONG',
  'SELECT
     COALESCE(descendant.id, flow_ancestor.id) as arrived_id
   FROM
     slice as s LEFT JOIN
     DESCENDANT_SLICE(s.id) as descendant ON
       descendant.name = "Connector::DispatchMessage" AND
       EXTRACT_ARG(descendant.arg_set_id,
                   "chrome_mojo_event_info.mojo_interface_tag") =
          "viz.mojom.BeginFrameObserver" LEFT JOIN
     DIRECTLY_CONNECTED_FLOW(s.id) as flow LEFT JOIN
     ancestor_slice(COALESCE(flow.slice_out, s.id)) as flow_ancestor ON
       flow_ancestor.name = "Connector::DispatchMessage"  AND
       EXTRACT_ARG(flow_ancestor.arg_set_id,
                   "chrome_mojo_event_info.mojo_interface_tag") =
          "viz.mojom.CompositorFrameSinkClient"
   WHERE s.id = $id');

SELECT CREATE_FUNCTION(
  -- Given a slice_id get its end timestamp (I.E. ts + dur).
  'GET_END_TS(id LONG)',
  'LONG',
  'SELECT ts + dur FROM slice WHERE id = $id'
);

-- This is a heuristic (for scrolls) to find when the browser first gained
-- knowledge that a scroll would be starting, and then going back one step of
-- the flow to then see where it should look for tasks that blocked the browser
-- main thread. For events where this hueristic doesn't work it falls back on
-- the timestamp from the AsyncBegin step (I.E. the OS provided TouchMove
-- timestamp). This is important because when TouchMoves are blocking, the
-- scroll won't start until the TouchMove is ack'd and so we shouldn't treat the
-- entire period of time between the OS provided timestamp and when the
-- TouchMove is acked, only when the renderer sent the message to ack it on the
-- browser thread.
--
-- We bound our value inside the GestureScrollUpdate because of some weird cases
-- Where duplicate flow events, and others can cause the hueristics above to
-- fail.
DROP VIEW IF EXISTS {{prefix}}_find_browser_delay;
CREATE VIEW {{prefix}}_find_browser_delay AS
SELECT
  CASE WHEN
      browser_delay.prev_end IS NOT NULL AND
      browser_delay.prev_end < GET_END_TS(base.id) AND
      browser_delay.prev_end > base.ts THEN
    browser_delay.prev_end
  ELSE
    base.maybe_ancestor_ts
  END as ancestor_ts,
  *
FROM
  {{prefix}}_latency_info_flow_step as base LEFT JOIN (
    SELECT
      GET_END_TS(
        PREV_FLOW_ANCESTOR_ID(
          COALESCE(
            GET_TOUCH_LATENCYINFO_FLOW_SLICE(ancestor_id, ts),
            GET_FLING_ON_BROWSER(ancestor_id), ancestor_id))) as prev_end,
      prev_id
    FROM (
      SELECT
        LAG(step) OVER (PARTITION BY trace_id ORDER BY trace_id) as prev_step,
        LAG(id) OVER (PARTITION BY trace_id ORDER BY trace_id) as prev_id,
        *
      FROM {{prefix}}_latency_info_flow_step
    )
    WHERE prev_step = "AsyncBegin"
  ) AS browser_delay ON
      base.id = browser_delay.prev_id;

-- This is a heuristic to figure out which flow event properly joins this
-- {{gesture_update}}. This heuristic is only needed in traces before we added
-- {{id_field}}.
--
-- We select the first |ts| from a flow event after its corresponding
-- {{gesture_update}} has ended. This allows us to use this |ts| to contain all
-- flow events from the start of a particular gesture_slice_id (the slice id of
-- the async event) to that |ts|.
--
-- The reason for this is if these flow events share the same trace_id which can
-- occur if multiple chrome browsers are in the trace (webview & chrome for
-- example). We would normally add flow events from different gestures, but by
-- limiting by the {{gesture_update}} end we can prevent incorrect duplication.
-- This breaks of course if the same trace_id happens at the exact same time in
-- both browsers but this is hopefully unlikely.
DROP VIEW IF EXISTS {{prefix}}_max_latency_info_ts_per_trace_id;
CREATE VIEW {{prefix}}_max_latency_info_ts_per_trace_id AS
  SELECT
    gesture_slice_id,
    MIN(ts) AS max_flow_ts
  FROM {{prefix}}_find_browser_delay
  WHERE
    trace_id = {{prefix}}_trace_id AND
    ts > gesture_ts + {{prefix}}_dur
  GROUP BY gesture_slice_id;

-- As described by the comments about this uses the heuristic to remove any flow
-- events that aren't contained within the |max_flow_ts| and the beginning of
-- the {{gesture_update}}. This prevents other processes that share the same
-- trace_id from inserting events in the middle.
--
-- Note: Must be a TABLE because it uses a window function which can behave
--       strangely in views.
DROP TABLE IF EXISTS {{prefix}}_latency_info_flow_step_filtered;
CREATE TABLE {{prefix}}_latency_info_flow_step_filtered AS
  SELECT
    ROW_NUMBER() OVER (ORDER BY
      flow.{{id_field}} ASC, trace_id ASC, ts ASC) AS row_number,
    *
  FROM
    {{prefix}}_find_browser_delay flow JOIN
    {{prefix}}_max_latency_info_ts_per_trace_id max_flow on
    max_flow.gesture_slice_id = flow.gesture_slice_id
  WHERE
    ts >= gesture_ts AND
    ts <= max_flow_ts
  ORDER BY flow.{{id_field}} ASC, flow.trace_id ASC, flow.ts ASC;

-- Take all the LatencyInfo.Flow events and within a |trace_id| join it with the
-- previous and nextflows. Some events are 'Unknown' when they don't have a step
-- but occur in the middle of the critical path. Most of these are errors though
-- and we've weeded I think all of them out (citation needed).
--
-- Note: Must be a TABLE because it uses a window function which can behave
--       strangely in views.
DROP TABLE IF EXISTS {{prefix}}_latency_info_flow_null_step_removed;
CREATE TABLE {{prefix}}_latency_info_flow_null_step_removed AS
  SELECT
    ROW_NUMBER() OVER (ORDER BY
      curr.{{id_field}} ASC, curr.trace_id ASC, curr.ts ASC
    ) AS row_number,
    curr.id,
    curr.ts,
    curr.dur,
    curr.track_id,
    curr.trace_id,
    curr.{{id_field}},
    curr.avg_vsync_interval,
    curr.gesture_slice_id,
    curr.gesture_ts,
    curr.{{prefix}}_dur,
    curr.gesture_track_id,
    curr.jank,
    curr.ancestor_id,
    curr.ancestor_ts,
    curr.ancestor_dur,
    curr.ancestor_ts + curr.ancestor_dur AS ancestor_end,
    CASE WHEN curr.step IS NULL THEN
      CASE WHEN
          prev.{{id_field}} != curr.{{id_field}} OR
          prev.trace_id != curr.trace_id OR
          prev.trace_id IS NULL OR
          prev.step = 'AsyncBegin' THEN
        'Begin'
      ELSE
        CASE WHEN
            next.{{id_field}} != curr.{{id_field}} OR
            next.trace_id != curr.trace_id OR
            next.trace_id IS NULL THEN
          'End'
        ELSE
         'Unknown'
        END
      END
    ELSE curr.step END AS step
  FROM
    {{prefix}}_latency_info_flow_step_filtered curr LEFT JOIN
    {{prefix}}_latency_info_flow_step_filtered prev ON
      curr.row_number - 1 = prev.row_number LEFT JOIN
    {{prefix}}_latency_info_flow_step_filtered next ON
      curr.row_number + 1 = next.row_number
  ORDER BY curr.{{id_field}} ASC, curr.trace_id ASC, curr.ts ASC;

-- Now that we've got the steps all named properly we want to join them with the
-- next step so we can compute the difference between the end of the current
-- step and the beginning of the next step.
DROP VIEW IF EXISTS {{prefix}}_flow_event;
CREATE VIEW {{prefix}}_flow_event AS
  SELECT
    curr.trace_id,
    curr.id,
    curr.ts,
    curr.dur,
    curr.track_id,
    curr.{{id_field}},
    curr.avg_vsync_interval,
    curr.gesture_slice_id AS {{prefix}}_slice_id,
    curr.gesture_ts AS {{prefix}}_ts,
    curr.{{prefix}}_dur AS {{prefix}}_dur,
    curr.gesture_track_id AS {{prefix}}_track_id,
    curr.jank,
    curr.step,
    curr.ancestor_id,
    curr.ancestor_ts,
    curr.ancestor_dur,
    curr.ancestor_end,
    next.id as next_id,
    next.ts AS next_ts,
    next.dur AS next_dur,
    next.track_id AS next_track_id,
    next.trace_id AS next_trace_id,
    next.step AS next_step,
    CASE WHEN next.trace_id = curr.trace_id THEN
      next.ancestor_ts
    ELSE
      NULL
    END AS maybe_next_ancestor_ts
  FROM
    {{prefix}}_latency_info_flow_null_step_removed curr LEFT JOIN
    {{prefix}}_latency_info_flow_null_step_removed next ON
    curr.row_number + 1 = next.row_number
  ORDER BY curr.{{id_field}}, curr.trace_id, curr.ts;
