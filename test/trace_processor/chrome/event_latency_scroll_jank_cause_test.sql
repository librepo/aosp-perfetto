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

SELECT RUN_METRIC('chrome/event_latency_scroll_jank_cause.sql');

SELECT
    event_type,
    ts,
    dur,
    jank,
    next_jank,
    next_jank_delta_durs_ns,
    next_jank_delta_dur_pct,
    next_jank_causes,
    next_jank_causing_breakdown_ts,
    next_jank_causing_breakdown_durs,
    next_jank_delta_durs_ns,
    prev_jank,
    prev_jank_delta_dur_pct,
    prev_jank_causes,
    prev_jank_causing_breakdown_ts,
    prev_jank_causing_breakdown_durs,
    prev_jank_delta_durs_ns
FROM scroll_jank_cause_per_event_latency
ORDER by ts;

