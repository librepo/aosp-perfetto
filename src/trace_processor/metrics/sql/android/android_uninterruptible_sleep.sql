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

-- SELECT utid as thread_utid, SUM(sched_slice.dur) as thread_sleep_duration from sched_slice where end_state == "D" group by utid order by SUM(sched_slice.dur) DESC;

DROP VIEW IF EXISTS names_and_durations;
CREATE VIEW names_and_durations AS
SELECT
    sched_slice.utid AS thread_utid,
    SUM(sched_slice.dur) AS total_dur,
    thread.name as thread_name
FROM sched_slice
INNER JOIN thread on sched_slice.utid=thread.utid
GROUP BY thread.utid;

DROP VIEW IF EXISTS uninterruptible_sleeps;
CREATE VIEW uninterruptible_sleeps AS
SELECT
        names_and_durations.thread_utid AS thread_utid,
        names_and_durations.thread_name AS thread_name,
        names_and_durations.total_dur AS total_dur,
        SUM(sched_slice.dur) AS uninterruptible_sleep_dur
FROM names_and_durations
INNER JOIN sched_slice ON sched_slice.utid=names_and_durations.thread_utid
WHERE sched_slice.end_state == "D"
GROUP BY names_and_durations.thread_utid;

DROP VIEW IF EXISTS android_uninterruptible_sleep_output;
CREATE VIEW android_uninterruptible_sleep_output AS
SELECT AndroidUninterruptileSleepMetric(
    'thread_uninterruptible_sleep', (
        SELECT RepeatedField(
            ThreadUninterruptibleSleepTime(
                'name', thread_name,
                'utid', thread_utid,
                'uninterruptible_sleep_dur', uninterruptible_sleep_dur,
                'total_dur', total_dur
            )
        )
        FROM uninterruptible_sleeps)
);
