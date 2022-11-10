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
-- Calculating how often each breakdown causes a scroll jank.
-- We define that a breakdown causes a scroll jank in the janky EventLatency event if it increased
-- more than other breakdowns relatevly to its neigbour EventLatency events.
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.


SELECT RUN_METRIC('chrome/event_latency_scroll_jank.sql');

-- Add a jank indicator to each breakdown. Jank indicator is related to an entire EventLatency envent, not only to a breakdown.
DROP VIEW IF EXISTS event_latency_scroll_breakdowns_jank;
CREATE VIEW event_latency_scroll_breakdowns_jank
AS
SELECT
  event_latency_breakdowns.*,
  scroll_event_latency_jank.jank,
  scroll_event_latency_jank.next_jank,
  scroll_event_latency_jank.prev_jank,
  scroll_event_latency_jank.next_id as next_event_latency_id,
  scroll_event_latency_jank.prev_id as prev_event_latency_id
FROM event_latency_breakdowns JOIN scroll_event_latency_jank
ON event_latency_breakdowns.event_latency_id = scroll_event_latency_jank.id
WHERE event_latency_breakdowns.event_type in ("GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE", "INERTIAL_GESTURE_SCROLL_UPDATE");

-- For EventLatency events which are janky relatively to its next EventLatency event,
-- calulates deltas between its breakdowns and next EventLatencys breakdowns.
SELECT RUN_METRIC(
  'chrome/event_latency_scroll_jank_cause_helper.sql',
  'neighbour', 'next');

-- For EventLatency events which are janky relatively to its prev EventLatency event,
-- calulates deltas between its breakdowns and prev EventLatencys breakdowns.
SELECT RUN_METRIC(
  'chrome/event_latency_scroll_jank_cause_helper.sql',
  'neighbour', 'prev');

-- Create a table view with the next and prevous jank causes per EventLatency.
DROP VIEW IF EXISTS scroll_jank_cause_per_event_latency;
CREATE VIEW scroll_jank_cause_per_event_latency
AS
SELECT
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_id, prev_scroll_jank_cause_per_event_latency.event_latency_id) as event_latency_id,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_track_id, prev_scroll_jank_cause_per_event_latency.event_latency_track_id) as track_id,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_ts, prev_scroll_jank_cause_per_event_latency.event_latency_ts) as ts,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_dur, prev_scroll_jank_cause_per_event_latency.event_latency_dur) as dur,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_type, prev_scroll_jank_cause_per_event_latency.event_type) as event_type,
  COALESCE(next_scroll_jank_cause_per_event_latency.jank, prev_scroll_jank_cause_per_event_latency.jank) as jank,

  next_scroll_jank_cause_per_event_latency.next_jank as next_jank,
  next_scroll_jank_cause_per_event_latency.next_event_latency_id as next_event_latency_id,
  next_scroll_jank_cause_per_event_latency.delta_dur_pct as next_jank_delta_dur_pct,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_names as next_jank_causes,
  next_scroll_jank_cause_per_event_latency.delta_durs_ns as next_jank_delta_durs_ns,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ts as next_jank_causing_breakdown_ts,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_next_durs as next_jank_causing_breakdown_durs,

  prev_scroll_jank_cause_per_event_latency.prev_jank as prev_jank,
  prev_scroll_jank_cause_per_event_latency.prev_event_latency_id as prev_event_latency_id,
  prev_scroll_jank_cause_per_event_latency.delta_dur_pct as prev_jank_delta_dur_pct,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_names as prev_jank_causes,
  prev_scroll_jank_cause_per_event_latency.delta_durs_ns as prev_jank_delta_durs_ns,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ts as prev_jank_causing_breakdown_ts,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_prev_durs as prev_jank_causing_breakdown_durs
FROM next_scroll_jank_cause_per_event_latency FULL JOIN prev_scroll_jank_cause_per_event_latency
ON next_scroll_jank_cause_per_event_latency.event_latency_id = prev_scroll_jank_cause_per_event_latency.event_latency_id;

-- Calculate how often each breakdown is a main cause of jank.
DROP VIEW IF EXISTS event_latency_scroll_jank_cause;
CREATE VIEW event_latency_scroll_jank_cause
AS
SELECT
name as breakdown_name,
SUM(cnt) as cnt
FROM (
  SELECT * FROM event_latency_scroll_breakdowns_next_jank_cause_cnt
  UNION
  SELECT * FROM event_latency_scroll_breakdowns_prev_jank_cause_cnt)
GROUP BY name;
