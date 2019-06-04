--
-- Copyright 2019 The Android Open Source Project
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

-- Create all the views used to aggregate CPU data.
CREATE VIEW cpu_avg_freq AS
SELECT
  ref as cpu_id,
  ts as start_ts,
  LEAD(ts, 1, end_ts) OVER (PARTITION by ref ORDER BY ts) AS end_ts,
  LEAD(ts, 1, end_ts) OVER (PARTITION by ref ORDER BY ts) - ts AS dur,
  value as freq
FROM counters,
     trace_bounds
WHERE name='cpufreq';

---CREATE VIEW cpu_per_process AS
---SELECT process.name AS proc_name,
---       upid,
---       cpu,
---       SUM(cpu_sec) AS duration
---FROM(SELECT cpu, utid, SUM(dur)/1e9 AS cpu_sec
  ---   FROM sched GROUP BY utid)
    --- LEFT JOIN thread USING(utid)
     ---LEFT JOIN process USING(upid)
---GROUP BY upid, cpu
---ORDER BY duration DESC;

CREATE VIEW cpu_per_process AS
select proc_name, cpu, cpu_sec AS duration, upid from (select process.name as proc_name, upid, cpu, cpu_sec from (select cpu, utid, sum(dur)/1e9 as cpu_sec from sched group by utid) left join thread using(utid) left join process using(upid)) group by upid, cpu order by cpu_sec desc;


CREATE VIEW thread_sched AS
SELECT ts, ts_end, cpu, thread.name AS thread_name, upid, utid, pid, process.name AS process_name
FROM thread
LEFT JOIN sched USING(utid)
JOIN process USING(upid);


