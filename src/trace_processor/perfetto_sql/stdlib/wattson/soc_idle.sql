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

INCLUDE PERFETTO MODULE counters.intervals;

-- Counter information for each idle state change for each cluster. Finds each time
-- region where a cluster idle state is constant.
CREATE PERFETTO TABLE wattson_cluster_idle_counters(

-- Counter id.

id INT,

-- Joinable with 'counter_track.id'.

track_id INT,

-- Starting timestamp of the counter.

ts LONG,

-- Duration in which the counter is contant and idle state doesn't change.

dur INT,

-- Idle state of the cluster that corresponds to this counter. An idle state of -1

-- is defined to be active state for the cluster, and the larger the integer, the

-- deeper the idle state of the cluster. NULL if not found or undefined.

idle INT,

-- Cluster that corresponds to this counter.

cluster_id INT

)

AS

SELECT
  count_w_dur.id,
  count_w_dur.track_id,
  count_w_dur.ts,
  count_w_dur.dur,
  CASE
    WHEN ct.name = 'CAL_CLUSTER_ENABLE_1 Frequency' THEN 1
    WHEN ct.name = 'CAL_CLUSTER_ENABLE_2 Frequency' THEN 2
    ELSE NULL
  END AS cluster_id,
  IIF(count_w_dur.value = 1, -1, count_w_dur.value) AS idle
FROM
counter_leading_intervals!((
    SELECT c.*
    FROM counter c
    JOIN counter_track ct
    ON ct.id = c.track_id and ct.name GLOB 'CAL_CLUSTER*Frequency'
)) count_w_dur
JOIN counter_track ct
ON track_id = ct.id;

-- Counter information for each idle state change for the CPU system. Finds each time
-- region where the system idle state is constant.
CREATE PERFETTO TABLE wattson_system_idle_counters(

-- Counter id.

id INT,

-- Joinable with 'counter_track.id'.

track_id INT,

-- Starting timestamp of the counter.

ts LONG,

-- Duration in which the counter is contant and idle state doesn't change.

dur INT,

-- Idle state of the system that corresponds to this counter. An idle state of -1

-- is defined to be active state for the system, and the larger the integer, the

-- deeper the idle state of the system. NULL if not found or undefined.

idle INT

)

AS

SELECT
  count_w_dur.id,
  count_w_dur.track_id,
  count_w_dur.ts,
  count_w_dur.dur,
  (count_w_dur.value -1) AS idle
FROM
counter_leading_intervals!((
    SELECT c.*
    FROM counter c
    JOIN counter_track ct
    ON ct.id = c.track_id and ct.name GLOB 'CAL_PM*Frequency'
)) count_w_dur
JOIN counter_track ct
ON track_id = ct.id;


-- idle_slices_clusterx has CLUSTERx specific idle state slices

CREATE PERFETTO TABLE _idle_slices_cluster0
AS
SELECT idle AS cluster_idle_0, ts, dur
FROM wattson_cluster_idle_counters
WHERE cluster_id = 0;

CREATE PERFETTO TABLE _idle_slices_cluster1
AS
SELECT idle AS cluster_idle_1, ts, dur
FROM wattson_cluster_idle_counters
WHERE cluster_id = 1;

CREATE PERFETTO TABLE _idle_slices_cluster2
AS
SELECT idle AS cluster_idle_2, ts, dur
FROM wattson_cluster_idle_counters
WHERE cluster_id = 2;

-- SPAN_OUTER_JOIN of all cluster idle state tables

CREATE VIRTUAL TABLE _idle_slices_cluster01
USING
  SPAN_OUTER_JOIN(_idle_slices_cluster0, _idle_slices_cluster1);

CREATE VIRTUAL TABLE _idle_slices_cluster012
USING
  SPAN_OUTER_JOIN(_idle_slices_cluster01, _idle_slices_cluster2);

-- Table that holds time slices of entire trace with the idle state
-- transition information of every cluster in the system.
CREATE PERFETTO TABLE _cluster_idle_all
AS
SELECT * FROM _idle_slices_cluster012;

-- Table that holds time slices of entire trace with the idle state
-- transition information of the system.
CREATE PERFETTO TABLE _system_idle_all
AS
SELECT idle AS system_idle, ts, dur
FROM wattson_system_idle_counters;
