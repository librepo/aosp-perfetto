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
-- relatively to its {{neighbor}} EventLatency event and breakdowns of {{neighbor}} EventLatencys events.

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
    cur_breakdowns.dur - COALESCE({{neighbour}}_breakdowns.dur, 0) as delta_dur_ns
FROM event_latency_scroll_breakdowns_jank as cur_breakdowns LEFT JOIN event_latency_scroll_breakdowns_jank as {{neighbour}}_breakdowns
ON cur_breakdowns.{{neighbour}}_event_latency_id = {{neighbour}}_breakdowns.event_latency_id AND
    cur_breakdowns.name = {{neighbour}}_breakdowns.name
WHERE cur_breakdowns.{{neighbour}}_jank = 1;
