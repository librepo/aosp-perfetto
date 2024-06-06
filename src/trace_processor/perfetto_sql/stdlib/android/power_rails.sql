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
--

INCLUDE PERFETTO MODULE counters.intervals;

-- Android power rails counters.
CREATE PERFETTO TABLE android_power_rails_counters (
    -- `counter.id`
    id INT,
    -- Counter timestamp.
    ts INT,
    -- Counter duration.
    dur INT,
    -- Power rail track id. Alias of `counter_track.id`.
    track_id INT,
    -- Power rail name. Alias of `counter_track.name`.
    power_rail_name INT,
    -- Power rails counter value in micro watts.
    value DOUBLE,
    -- Difference between current and previous value.
    delta_value DOUBLE
) AS
WITH counter_table AS (
SELECT
    c.*
FROM counter c
JOIN counter_track t ON c.track_id = t.id
WHERE name GLOB 'power.*'
)
SELECT 
    c.id, 
    c.ts, 
    c.dur, 
    c.track_id, 
    t.name AS power_rail_name, 
    c.value,
    c.delta_value
FROM counter_leading_intervals!(counter_table) c
JOIN counter_track t ON c.track_id = t.id;
