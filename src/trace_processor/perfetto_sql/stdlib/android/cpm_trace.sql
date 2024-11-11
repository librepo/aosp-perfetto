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

-- Tracks for CPM Trace events originating from the
-- `cpm_trace/param_set_value_cpm` Linux ftrace tracepoint.
--
-- This tracepoint is usually only available on selected Android devices.
CREATE PERFETTO TABLE android_cpm_trace_track(
  -- Unique identifier for this track. Joinable with track.id.
  id UINT,
  -- The track name for which events were emitted.
  name STRING)
AS
SELECT
  id,
  extract_arg(dimension_arg_set_id, 'name') AS name
FROM track
WHERE classification = 'android_cpm_trace';
