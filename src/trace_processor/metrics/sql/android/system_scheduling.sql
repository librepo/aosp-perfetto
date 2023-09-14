--
-- Copyright 2023 The Android Open Source Project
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

DROP VIEW IF EXISTS process_names_and_durations;
CREATE VIEW process_names_and_durations AS
SELECT
    process.name AS process_name,
    process.upid AS upid,
    SUM(CASE WHEN thread_state.state="D" then thread_state.dur ELSE 0 END) AS uint_sleep_dur,
    SUM(thread_state.dur) as total_dur
FROM process
INNER JOIN thread ON thread.upid=process.upid
INNER JOIN thread_state ON thread.utid=thread_state.utid
WHERE process.name="system_server" OR process.name="com.android.systemui" OR process.name="com.google.android.apps.nexuslauncher"
    OR process.name="com.android.systemui" OR process.name="com.google.android.gms.persistent"
GROUP BY process.name;

DROP VIEW IF EXISTS system_scheduling_output;
CREATE VIEW system_scheduling_output AS
SELECT SystemSchedulingMetric(
    'process_state_durations', (
        SELECT RepeatedField(
            ProcessStateDurations(
                'name', process_name,
                'total_dur', total_dur,
                'uninterruptible_sleep_dur', uint_sleep_dur
            )
        )
    FROM process_names_and_durations)
);