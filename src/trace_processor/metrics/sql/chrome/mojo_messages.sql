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

-- View containing the following info from Mojo message events:
--  - Message event time relative to the beginning of the trace, in seconds
--  - Process name
--  - Process identifier (useful for distinguishing renderers)
--  - Thread name
--  - Event name
INCLUDE PERFETTO MODULE slices.with_context;

DROP VIEW IF EXISTS chrome_mojo_messages_unagg;
CREATE PERFETTO VIEW chrome_mojo_messages_unagg AS
  SELECT
    (ts - (SELECT start_ts FROM trace_bounds)) / 1000000000.0 AS ts_delta,
    process_name,
    thread_slice.pid,
    thread_name,
    name AS event_name
    FROM thread_slice
    WHERE (category IS 'mojom' AND name GLOB 'Send *') OR
          (category IS 'mojom' AND name GLOB 'Call *') OR
          (category IS 'toplevel' AND name GLOB 'Receive *') OR
          (category IS 'toplevel' AND name IS 'Closed mojo endpoint')
    ORDER BY ts;
