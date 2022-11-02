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
-- Calculating how often which breakdown causes a scroll jank.
-- We define that a breakdown causes a scroll jank in the janky EventLatency event if it increased
-- more than other breakdowns relatevly to its neigbour EventLatency events.
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.


SELECT RUN_METRIC('chrome/event_latency_scroll_jank.sql');

DROP VIEW IF EXISTS scroll_event_latency;
CREATE VIEW scroll_event_latency
AS
SELECT *
FROM event_latency_breakdowns
WHERE event_type in ("GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE", "INERTIAL_GESTURE_SCROLL_UPDATE");

-- Add a jank indicator to each breakdown. Jank indicator is related to an entire EventLatency envent, not only to a breakdown.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_jank;
CREATE VIEW scroll_event_latency_breakdowns_jank
AS
SELECT
  scroll_event_latency.*,
  scroll_event_latency_jank.jank,
  scroll_event_latency_jank.next_jank,
  scroll_event_latency_jank.prev_jank,
  scroll_event_latency_jank.next_id as next_event_latency_id,
  scroll_event_latency_jank.prev_id as prev_event_latency_id
FROM scroll_event_latency JOIN scroll_event_latency_jank
ON scroll_event_latency.event_latency_id = scroll_event_latency_jank.id;

--
-- Calculating the jank cause for EventLatency events which are janky relatevly to its next EventLatency event.
--

-- For EventLatency events which are janky relatevly to its next EventLatency event,
-- calulates deltas between its breakdowns and next EventLatency's breakdowns.
--
-- For breakdowns that exist in the current EventLatency event, but not in the next EventLatency event,
-- set duration as 0.
-- Breakdowns that exist in the next EventLatency event, but not in the current EventLatency event, are ignored.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_deltas;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_deltas
AS
SELECT
  cur_breakdowns.*,
  next_breakdowns.event_type as next_event_type,
  next_breakdowns.dur as next_dur,
  cur_breakdowns.dur - COALESCE(next_breakdowns.dur, 0) as delta_dur_ns,
  100.0 * (cur_breakdowns.dur - COALESCE(next_breakdowns.dur, 0)) / max(cur_breakdowns.dur, COALESCE(next_breakdowns.dur, 0)) as delta_dur_pct
FROM scroll_event_latency_breakdowns_jank as cur_breakdowns LEFT JOIN scroll_event_latency_breakdowns_jank as next_breakdowns
ON cur_breakdowns.next_event_latency_id = next_breakdowns.event_latency_id AND
   cur_breakdowns.name = next_breakdowns.name
WHERE cur_breakdowns.next_jank = 1;

-- For EventLatency events from "scroll_event_latency_breakdowns_next_jank_deltas" table,
-- selecting the breakdown wich has a maximum percentage delta.
-- We will consider breakdowns wich has a maximum percentage delta as a main cause of a next jank for this EventLatency event.
DROP VIEW IF EXISTS next_max_delta_dur_pct_per_event_latency;
CREATE VIEW next_max_delta_dur_pct_per_event_latency
AS
SELECT
  event_latency_id,
  MAX(delta_dur_pct) as max_delta_dur_pct
FROM scroll_event_latency_breakdowns_next_jank_deltas
GROUP BY event_latency_id;

-- Selecting breakdowns which have a maximum percentage delta as a main causes of a next jank for this EventLatency event.
-- There can be many breakdowns with a maximum percentage delta.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_cause;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_cause
AS
SELECT
  scroll_event_latency_breakdowns_next_jank_deltas.*
FROM next_max_delta_dur_pct_per_event_latency JOIN scroll_event_latency_breakdowns_next_jank_deltas
ON next_max_delta_dur_pct_per_event_latency.event_latency_id = scroll_event_latency_breakdowns_next_jank_deltas.event_latency_id AND
   next_max_delta_dur_pct_per_event_latency.max_delta_dur_pct = scroll_event_latency_breakdowns_next_jank_deltas.delta_dur_pct;

-- Calculate how often each breakdown is a main cause of a next jank for EventLatency events.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_cause_cnt;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_cause_cnt
AS
SELECT
  name,
  COUNT(*) as cnt
FROM scroll_event_latency_breakdowns_next_jank_cause
GROUP BY name;

-- Create a table view with the next scroll jank causes per EventLatency event.
-- Since one EventLatency event can have many next jank causes, they are put into an array in one column.
DROP VIEW IF EXISTS next_scroll_jank_cause_per_event_latency;
CREATE VIEW next_scroll_jank_cause_per_event_latency
AS
SELECT
  event_latency_id,
  delta_dur_ns,
  delta_dur_pct,
  group_concat(slice_id, ',') as jank_causing_breakdown_ids,
  group_concat(name, ',') as jank_causing_breakdown_names,
  group_concat(dur, ',') as jank_causing_breakdowns_durs,
  group_concat(next_dur, ',') as jank_causing_breakdown_next_durs,
  group_concat(delta_dur_ns, ',') as delta_durs_ns,
  group_concat(ts, ',') as jank_causing_breakdown_ts,
  event_latency_dur,
  event_latency_ts,
  event_type,
  jank,
  next_jank,
  prev_jank,
  next_event_latency_id,
  prev_event_latency_id,
  track_id,
  event_latency_track_id
FROM scroll_event_latency_breakdowns_next_jank_cause
GROUP BY event_latency_id;

--
-- Calculating the jank cause for EventLatency events which are janky relatevly to its previous EventLatency event.
--

-- For EventLatency events which are janky relatevly to its previous EventLatency event,
-- calulates deltas between its breakdowns and previous EventLatency's breakdowns.
--
-- For breakdowns that exist in the current EventLatency event, but not in the previous EventLatency event,
-- set duration as 0.
-- Breakdowns that exist in the previous EventLatency event, but not in the current EventLatency event, are ignored.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_deltas;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_deltas
AS
SELECT
  cur_breakdowns.*,
  prev_breakdowns.event_type as prev_event_type,
  prev_breakdowns.dur as prev_dur,
  cur_breakdowns.dur - COALESCE(prev_breakdowns.dur, 0) as delta_dur_ns,
  100.0 * (cur_breakdowns.dur - COALESCE(prev_breakdowns.dur, 0)) / max(cur_breakdowns.dur, COALESCE(prev_breakdowns.dur, 0)) as delta_dur_pct
FROM scroll_event_latency_breakdowns_jank as cur_breakdowns LEFT JOIN scroll_event_latency_breakdowns_jank as prev_breakdowns
ON cur_breakdowns.prev_event_latency_id = prev_breakdowns.event_latency_id AND
   cur_breakdowns.name = prev_breakdowns.name
WHERE cur_breakdowns.prev_jank = 1;

-- For EventLatency events from "scroll_event_latency_breakdowns_prev_jank_deltas" table,
-- selecting the breakdown wich has a maximum percentage delta.
-- We will consider breakdowns wich has a maximum percentage delta as a main cause of a prev jank for this EventLatency event.
DROP VIEW IF EXISTS prev_max_delta_dur_pct_per_event_latency;
CREATE VIEW prev_max_delta_dur_pct_per_event_latency
AS
SELECT
  event_latency_id,
  MAX(delta_dur_pct) as max_delta_dur_pct
FROM scroll_event_latency_breakdowns_prev_jank_deltas
GROUP BY event_latency_id;

-- Selecting breakdowns which have a maximum percentage delta as a main causes of a preve jank for this EventLatency event.
-- There can be many breakdowns with a maximum percentage delta.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_cause;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_cause
AS
SELECT
  scroll_event_latency_breakdowns_prev_jank_deltas.*
FROM prev_max_delta_dur_pct_per_event_latency JOIN scroll_event_latency_breakdowns_prev_jank_deltas
ON prev_max_delta_dur_pct_per_event_latency.event_latency_id = scroll_event_latency_breakdowns_prev_jank_deltas.event_latency_id AND
   prev_max_delta_dur_pct_per_event_latency.max_delta_dur_pct = scroll_event_latency_breakdowns_prev_jank_deltas.delta_dur_pct;

-- Calculate how often each breakdown is a main cause of a prev jank for EventLatency events.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_cause_cnt;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_cause_cnt
AS
SELECT
  name,
  COUNT(*) as cnt
FROM scroll_event_latency_breakdowns_prev_jank_cause
GROUP BY name;

-- Create a table view with the prev scroll jank causes per EventLatency event.
-- Since one EventLatency event can have many prev jank causes, they are put into an array in one column.
DROP VIEW IF EXISTS prev_scroll_jank_cause_per_event_latency;
CREATE VIEW prev_scroll_jank_cause_per_event_latency
AS
SELECT
  event_latency_id,
  delta_dur_pct,
  group_concat(slice_id, ',') as jank_causing_breakdown_ids,
  group_concat(name, ',') as jank_causing_breakdown_names,
  group_concat(dur, ',') as jank_causing_breakdowns_durs,
  group_concat(prev_dur, ',') as jank_causing_breakdown_prev_durs,
  group_concat(delta_dur_ns, ',') as delta_durs_ns,
  group_concat(ts, ',') as jank_causing_breakdown_ts,
  event_latency_dur,
  event_latency_ts,
  event_type,
  jank,
  next_jank,
  prev_jank,
  next_event_latency_id,
  prev_event_latency_id,
  track_id,
  event_latency_track_id
FROM scroll_event_latency_breakdowns_prev_jank_cause
GROUP BY event_latency_id;

--
-- Results
--

-- Calculate how often each breakdown is a main cause of jank.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_jank_cause_cnt;
CREATE VIEW scroll_event_latency_breakdowns_jank_cause_cnt
AS
SELECT
name as breakdown_name,
SUM(cnt) as cnt
FROM (
  SELECT * FROM scroll_event_latency_breakdowns_next_jank_cause_cnt
  UNION
  SELECT * FROM scroll_event_latency_breakdowns_prev_jank_cause_cnt)
GROUP BY name;

-- Create a table view with the next and prevous jank causes per EventLatency.
DROP VIEW IF EXISTS scroll_jank_cause_per_event_latency;
CREATE VIEW scroll_jank_cause_per_event_latency
AS
SELECT
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_id, prev_scroll_jank_cause_per_event_latency.event_latency_id) as event_latency_id,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_track_id, prev_scroll_jank_cause_per_event_latency.event_latency_track_id) as track_id,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_type, prev_scroll_jank_cause_per_event_latency.event_type) as event_type,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_ts, prev_scroll_jank_cause_per_event_latency.event_latency_ts) as ts,
  COALESCE(next_scroll_jank_cause_per_event_latency.event_latency_dur, prev_scroll_jank_cause_per_event_latency.event_latency_dur) as dur,
  COALESCE(next_scroll_jank_cause_per_event_latency.jank, prev_scroll_jank_cause_per_event_latency.jank) as jank,

  next_scroll_jank_cause_per_event_latency.next_jank as next_jank,
  next_scroll_jank_cause_per_event_latency.next_event_latency_id as next_event_latency_id,
  next_scroll_jank_cause_per_event_latency.delta_dur_pct as next_jank_delta_dur_pct,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_names as next_jank_causes,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ids as next_jank_cause_slice_ids,
  next_scroll_jank_cause_per_event_latency.delta_durs_ns as next_jank_delta_durs_ns,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ts as next_jank_causing_breakdown_ts,
  next_scroll_jank_cause_per_event_latency.jank_causing_breakdown_next_durs as next_jank_causing_breakdown_durs,

  prev_scroll_jank_cause_per_event_latency.prev_jank as prev_jank,
  prev_scroll_jank_cause_per_event_latency.prev_event_latency_id as prev_event_latency_id,
  prev_scroll_jank_cause_per_event_latency.delta_dur_pct as prev_jank_delta_dur_pct,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_names as prev_jank_causes,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ids as prev_jank_cause_slice_ids,
  prev_scroll_jank_cause_per_event_latency.delta_durs_ns as prev_jank_delta_durs_ns,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_ts as prev_jank_causing_breakdown_ts,
  prev_scroll_jank_cause_per_event_latency.jank_causing_breakdown_prev_durs as prev_jank_causing_breakdown_durs
FROM next_scroll_jank_cause_per_event_latency FULL JOIN prev_scroll_jank_cause_per_event_latency
ON next_scroll_jank_cause_per_event_latency.event_latency_id = prev_scroll_jank_cause_per_event_latency.event_latency_id;
