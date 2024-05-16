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

INCLUDE PERFETTO MODULE cpu.utilization.thread;

CREATE PERFETTO FUNCTION sched_thread_utilization_per_period(
    interval INT,
    utid INT
)
RETURNS TABLE(
  ts INT,
  utilization DOUBLE,
  unnormalized_utilization DOUBLE
) AS
SELECT * FROM cpu_thread_utilization_per_period($interval, $utid);

CREATE PERFETTO FUNCTION sched_thread_utilization_per_second(
  utid INT
)
RETURNS TABLE (
  ts INT,
  utilization DOUBLE,
  unnormalized_utilization DOUBLE
) AS
SELECT * FROM cpu_thread_utilization_per_second($utid);