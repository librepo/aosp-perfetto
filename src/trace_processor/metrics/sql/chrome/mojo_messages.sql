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
--  - Message event time relative to the beginning of the trace
--  - Process name
--  - Process identifier (useful for distinguishing renderers)
--  - Thread name
--  - Message event text
DROP VIEW IF EXISTS chrome_mojo_messages;
CREATE VIEW chrome_mojo_messages AS
  SELECT
    (ts - (SELECT start_ts FROM trace_bounds)) / 1000000000.0 AS ts_delta,
    internal_process.name AS process_name,
    internal_process.id AS upid, -- Internal PID, not the OS PID
    internal_thread.name AS thread_name,
    thread_slice.name AS event_text
    FROM thread_slice
    JOIN thread_track ON thread_track.id = thread_slice.track_id
    JOIN internal_thread ON internal_thread.id = thread_track.utid
    JOIN internal_process ON internal_process.id = internal_thread.upid
    WHERE thread_slice.name GLOB '*mojo*' AND
          thread_slice.name IS NOT 'Send mojo message' AND
          thread_slice.name IS NOT 'mojo::Message::Message'
    ORDER BY ts;
