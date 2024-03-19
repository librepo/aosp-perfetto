--
-- Copyright 2024 The Android Open Source Project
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

INCLUDE PERFETTO MODULE intervals.intersect;

-- Time spent by CPU in each scheduling state in a provided interval.
CREATE PERFETTO FUNCTION cpu_states_time_in_interval(
    -- CPU id.
    cpu INT,
    -- Interval start.
    ts INT,
    -- Interval duration.
    dur INT
) RETURNS TABLE (
    -- End state. From `sched.end_state`.
    end_state STRING,
    -- Duration in state.
    dur INT
) AS
SELECT
    end_state,
    sum(ii.dur) AS dur
FROM sched
JOIN (
    SELECT * FROM _interval_intersect_single!(
        $ts, $dur,
        (SELECT id, ts, dur
        FROM sched
        WHERE cpu = $cpu AND dur != -1)))
    ii USING (id)
GROUP BY end_state;