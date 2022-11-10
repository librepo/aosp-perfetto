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

-- Helper functions which calculate jank deltas between breakdowns of EventLatency events which are janky 
-- relatively to its next/prev EventLatency event and breakdowns of next/prev EventLatencys events.

-- For breakdowns that exist in the current EventLatency but not the next EventLatency 
-- we use a default of 0 so that the full duration is considered when looking for the maximum increase.
-- Breakdowns that exist in the next EventLatency event, but not in the current EventLatency event,
-- are ignored because they do not cause a jank anyway.
DROP VIEW IF EXISTS event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas;
CREATE VIEW event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas
AS
SELECT
    cur_breakdowns.*,
    {{neighbour}}_breakdowns.event_type as {{neighbour}}_event_type,
    {{neighbour}}_breakdowns.dur as {{neighbour}}_dur,
    cur_breakdowns.dur - COALESCE({{neighbour}}_breakdowns.dur, 0) as delta_dur_ns,
    100.0 * (cur_breakdowns.dur - COALESCE({{neighbour}}_breakdowns.dur, 0)) / max(cur_breakdowns.dur, COALESCE({{neighbour}}_breakdowns.dur, 0)) as delta_dur_pct
FROM event_latency_scroll_breakdowns_jank as cur_breakdowns LEFT JOIN event_latency_scroll_breakdowns_jank as {{neighbour}}_breakdowns
ON cur_breakdowns.{{neighbour}}_event_latency_id = {{neighbour}}_breakdowns.event_latency_id AND
    cur_breakdowns.name = {{neighbour}}_breakdowns.name
WHERE cur_breakdowns.{{neighbour}}_jank = 1;

-- For EventLatency events from "event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas" table,
-- selecting the breakdown wich has a maximum percentage delta.
-- We will consider breakdowns wich has a maximum percentage delta as a main cause of 
-- a next/prev jank for this EventLatency event.
--
-- We use a percentage delta, not absolute one, because all breakdowns have a different typical duration.
-- So a slight increasing of a very long breakdown can have a large absolute delta (compare to breakdowns
-- which usually are short), but small percantage delta. Our goal is to find breakdowns which have 
-- changed abnormally relative to their next/prev value, so we take a percentage delta. 
DROP VIEW IF EXISTS {{neighbour}}_max_delta_dur_pct_per_event_latency;
CREATE VIEW {{neighbour}}_max_delta_dur_pct_per_event_latency
AS
SELECT
    event_latency_id,
    MAX(delta_dur_pct) as max_delta_dur_pct
FROM event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas
GROUP BY event_latency_id;

-- Selecting breakdowns which have a maximum percentage delta as a main causes of 
-- a next/prev jank for this EventLatency event.
-- There can be many breakdowns with a maximum percentage delta.
DROP VIEW IF EXISTS event_latency_scroll_breakdowns_{{neighbour}}_jank_cause;
CREATE VIEW event_latency_scroll_breakdowns_{{neighbour}}_jank_cause
AS
SELECT
    event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas.*
FROM {{neighbour}}_max_delta_dur_pct_per_event_latency JOIN event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas
ON {{neighbour}}_max_delta_dur_pct_per_event_latency.event_latency_id = event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas.event_latency_id AND
    {{neighbour}}_max_delta_dur_pct_per_event_latency.max_delta_dur_pct = event_latency_scroll_breakdowns_{{neighbour}}_jank_deltas.delta_dur_pct;


-- Calculate how often each breakdown is a main cause of a next/prev jank for EventLatency events.
DROP VIEW IF EXISTS event_latency_scroll_breakdowns_{{neighbour}}_jank_cause_cnt;
CREATE VIEW event_latency_scroll_breakdowns_{{neighbour}}_jank_cause_cnt
AS
SELECT
  name,
  COUNT(*) as cnt
FROM event_latency_scroll_breakdowns_{{neighbour}}_jank_cause
GROUP BY name;

-- Create a table view with the next/prev scroll jank causes per EventLatency event.
-- Since one EventLatency event can have many next/prev jank causes, they are put into an array in one column.
DROP VIEW IF EXISTS {{neighbour}}_scroll_jank_cause_per_event_latency;
CREATE VIEW {{neighbour}}_scroll_jank_cause_per_event_latency
AS
SELECT
  event_latency_id,
  event_latency_ts,
  event_latency_dur,
  event_latency_track_id,
  delta_dur_ns,
  delta_dur_pct,
  group_concat(name, ",") as jank_causing_breakdown_names,
  group_concat(dur, ",") as jank_causing_breakdowns_durs,
  group_concat({{neighbour}}_dur, ",") as jank_causing_breakdown_{{neighbour}}_durs,
  group_concat(delta_dur_ns, ",") as delta_durs_ns,
  group_concat(ts, ",") as jank_causing_breakdown_ts,
  event_type,
  jank,
  next_jank,
  prev_jank,
  next_event_latency_id,
  prev_event_latency_id,
  track_id
FROM event_latency_scroll_breakdowns_{{neighbour}}_jank_cause
GROUP BY event_latency_id;
