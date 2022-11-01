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

-- Calculating the jank cause for EventLatency events which are janky relatevly to its next EventLatency event.

-- For EventLatency events which are janky relatevly to its next EventLatency event,
-- calulates deltas between its breakdowns and next EventLatency's breakdowns.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_deltas;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_deltas
AS
SELECT
  cur_breakdowns.*,
  next_breakdowns.event_type as next_event_type,
  next_breakdowns.dur as next_dur,
  cur_breakdowns.dur - next_breakdowns.dur as delta_dur_ns,
  100.0 * (cur_breakdowns.dur - next_breakdowns.dur) / max(cur_breakdowns.dur, next_breakdowns.dur) as delta_dur_pct
FROM scroll_event_latency_breakdowns_jank as cur_breakdowns JOIN scroll_event_latency_breakdowns_jank as next_breakdowns
ON cur_breakdowns.next_event_latency_id = next_breakdowns.event_latency_id AND
   cur_breakdowns.name = next_breakdowns.name
WHERE cur_breakdowns.next_jank = 1;

-- For EventLatency events from "scroll_event_latency_breakdowns_next_jank_deltas" table,
-- choosing the breakdown wich has a maximum percentage delta.
-- We will consider this breakdown wich has a maximum percentage delta as a main cause of jank for this EventLatency event.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_cause;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_cause
AS
SELECT
  *,
  MAX(delta_dur_pct) as max_delta_dur_pct
FROM scroll_event_latency_breakdowns_next_jank_deltas
GROUP BY event_latency_id;

-- Calculate how often each breakdown is a main cause of jank for EventLatency events
-- which are janky relatevly to its next EventLatency event.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_next_jank_cause_cnt;
CREATE VIEW scroll_event_latency_breakdowns_next_jank_cause_cnt
AS
SELECT
  name,
  COUNT(*) as cnt
FROM scroll_event_latency_breakdowns_next_jank_cause
GROUP BY name;

-- Calculating the jank cause for EventLatency events which are janky relatevly to its previous EventLatency event.

-- For EventLatency events which are janky relatevly to its previous EventLatency event,
-- calulates deltas between its breakdowns and previous EventLatency's breakdowns.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_deltas;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_deltas
AS
SELECT
  cur_breakdowns.*,
  prev_breakdowns.event_type as prev_event_type,
  prev_breakdowns.dur as prev_dur,
  cur_breakdowns.dur - prev_breakdowns.dur as delta_dur_ns,
  100.0 * (cur_breakdowns.dur - prev_breakdowns.dur) / max(cur_breakdowns.dur, prev_breakdowns.dur) as delta_dur_pct
FROM scroll_event_latency_breakdowns_jank as cur_breakdowns JOIN scroll_event_latency_breakdowns_jank as prev_breakdowns
ON cur_breakdowns.prev_event_latency_id = prev_breakdowns.event_latency_id AND
   cur_breakdowns.name = prev_breakdowns.name
WHERE cur_breakdowns.prev_jank = 1;

-- For EventLatency events from "scroll_event_latency_breakdowns_prev_jank_deltas" table,
-- choosing the breakdown wich has a maximum percentage delta.
-- We will consider this breakdown wich has a maximum percentage delta as a main cause of jank for this EventLatency event.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_cause;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_cause
AS
SELECT
  *,
  MAX(delta_dur_pct) as max_delta_dur_pct
FROM scroll_event_latency_breakdowns_prev_jank_deltas
GROUP BY event_latency_id;

-- Calculate how often each breakdown is a main cause of jank for EventLatency events
-- which are janky relatevly to its previous EventLatency event.
DROP VIEW IF EXISTS scroll_event_latency_breakdowns_prev_jank_cause_cnt;
CREATE VIEW scroll_event_latency_breakdowns_prev_jank_cause_cnt
AS
SELECT
  name,
  COUNT(*) as cnt
FROM scroll_event_latency_breakdowns_prev_jank_cause
GROUP BY name;

-- Result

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
