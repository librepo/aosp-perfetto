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

-- Functions useful for filling the SystemState proto which gives
-- context to what was happening on the system during a startup.

-- Given a launch id and process name glob, returns the sched.dur if a process with
-- that name was running on a CPU concurrent to that launch.
SELECT CREATE_FUNCTION(
  'DUR_OF_PROCESS_RUNNING_CONCURRENT_TO_LAUNCH(launch_id INT, process_glob STRING)',
  'INT',
  '
      SELECT IFNULL(SUM(sched.dur), 0)
      FROM sched
      JOIN thread USING (utid)
      JOIN process USING (upid)
      JOIN (
        SELECT ts, ts_end
        FROM launches
        WHERE id = $launch_id
      ) launch
      WHERE
        process.name GLOB $process_glob AND
        sched.ts BETWEEN launch.ts AND launch.ts_end
  '
);

-- Find the ts of the first wakeup before the slice
SELECT CREATE_VIEW_FUNCTION(
  'FIRST_WAKEUP_BEFORE_THE_SLICE(utid INT, ts LONG)',
  'wakeup_ts LONG, waker_utid INT',
  '
    SELECT ts AS wakeup_ts, waker_utid
    FROM thread_state
    WHERE utid = $utid and ts < $ts and state = "R"
    ORDER BY ts DESC
    LIMIT 1
  '
);


-- Find the previous sched slice for the current utid.
SELECT CREATE_FUNCTION(
  'PREVIOUS_SCHED_SLICE_TS_FOR_UTID(utid INT, ts LONG)',
  'LONG',
  '
    SELECT ts
    FROM sched
    WHERE utid = $utid and ts < $ts
    ORDER BY ts DESC
    LIMIT 1
  '
);

--Is there previous sched slice for the current utid.
SELECT CREATE_FUNCTION(
  'IS_THERE_PREVIOUS_SCHED_SLICE_TS_FOR_UTID(utid INT, ts LONG)',
  'BOOL',
  '
    SELECT EXISTS(
      SELECT ts
      FROM sched
      WHERE utid = $utid and ts < $ts
      ORDER BY ts DESC
    )
  '
);

-- Find the sched slice with the utid of the waker running when the
-- sched wakeup occurred. This is the waker.
SELECT CREATE_FUNCTION(
  'WAKER_CPU_FOR_WAKER_UTID_AND_WAKEUP_TS(waker_utid INT, wakeup_ts INT)',
  'STRING',
  '
    SELECT CAST(cpu AS STRING)
    FROM sched
    WHERE
      utid = $waker_utid AND
      ts < $wakeup_ts AND
      ts + dur >= $wakeup_ts
    LIMIT 1
  '
);

-- Find the waker cpu for the slice if the waker slice is part of another launch.
SELECT CREATE_FUNCTION(
  'LAUNCH_WAKER_CPU_FOR_SLICE(utid INT, ts LONG)',
  'STRING',
  '
    SELECT WAKER_CPU_FOR_WAKER_UTID_AND_WAKEUP_TS(waker_utid, wakeup_ts)
    FROM FIRST_WAKEUP_BEFORE_THE_SLICE($utid, $ts)
    WHERE
      EXISTS(
          SELECT launch_id, utid
          FROM launch_threads
          WHERE utid = waker_utid
      )
      AND IS_THERE_PREVIOUS_SCHED_SLICE_TS_FOR_UTID($utid, $ts)
      AND wakeup_ts < PREVIOUS_SCHED_SLICE_TS_FOR_UTID($utid, $ts)
      AND WAKER_CPU_FOR_WAKER_UTID_AND_WAKEUP_TS(waker_utid, wakeup_ts) IS NOT NULL
   LIMIT 1
  '
);

-- If the launch is blocked by another launch.
SELECT CREATE_FUNCTION(
  'LAUNCH_BLOCKED_BY_ANOTHER(launch_id INT)',
  'BOOL',
  '
    SELECT EXISTS(
      SELECT slice_name
      FROM SLICES_FOR_LAUNCH($launch_id)
      WHERE LAUNCH_WAKER_CPU_FOR_SLICE(utid, slice_ts) IS NOT NULL
    )
  '
);



-- Given a launch id and slice name glob, returns the number of slices with that
-- name which start concurrent to that launch.
SELECT CREATE_FUNCTION(
  'COUNT_SLICES_CONCURRENT_TO_LAUNCH(launch_id INT, slice_glob STRING)',
  'INT',
  '
    SELECT COUNT(1)
    FROM slice
    JOIN (
      SELECT ts, ts_end
      FROM launches
      WHERE id = $launch_id
    ) launch
    WHERE
      slice.name GLOB $slice_glob AND
      slice.ts BETWEEN launch.ts AND launch.ts_end
  '
);
