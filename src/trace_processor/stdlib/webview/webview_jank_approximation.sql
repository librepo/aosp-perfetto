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

-- We approximate WebView-related app janks by selecting WebView renderer
-- slices and overlapping them with app jank slices for known apps.

-- Select all WebView processes
CREATE VIEW internal_webview_processes AS
SELECT * FROM process
WHERE name IN ('com.google.android.gm',
  'com.google.android.googlequicksearchbox',
  'com.google.android.apps.searchlite',
  'com.google.android.apps.magazines');

-- Select all system processes
CREATE VIEW internal_system_processes AS
SELECT * FROM process
WHERE name IN ('com.android.systemui',
  '/system/bin/surfaceflinger',
  'system_server');

-- Select all slices related to startup
CREATE TABLE internal_webview_browser_startup_slices AS
SELECT slice.id AS browser_startup_id, slice.ts, slice.dur
FROM slice
WHERE name = 'WebViewChromium.init';

-- Select all scheduler slices from WebView renderer processes
CREATE TABLE internal_webview_renderer_slices AS
SELECT sched_slice.id as renderer_id, sched_slice.ts, sched_slice.dur
FROM sched_slice
JOIN thread
USING(utid)
JOIN process
USING (upid)
WHERE process.name GLOB '*webview*Sand*';

-- Select all jank slices
CREATE TABLE internal_all_self_jank_slices AS
SELECT *
FROM actual_frame_timeline_slice
WHERE jank_type NOT IN ('None', 'Buffer Stuffing')
  AND jank_tag = 'Self Jank';

-- Select all jank slices from WebView processes
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIEW webview_app_jank_slices AS
SELECT * FROM internal_all_self_jank_slices
WHERE upid IN (SELECT upid FROM internal_webview_processes);

-- Select all jank slices from all processes except system processes
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIEW webview_all_app_jank_slices AS
SELECT * FROM internal_all_self_jank_slices
WHERE upid NOT IN (SELECT upid FROM internal_system_processes);

-- Select jank slices from WebView processes overlapping WebView renderer
-- scheduler slices
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIRTUAL TABLE webview_jank_slices
USING SPAN_JOIN(internal_webview_renderer_slices,
                webview_app_jank_slices);

-- Select jank slices overlapping WebView startup slices
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIRTUAL TABLE webview_browser_startup_jank_slices
USING SPAN_JOIN(internal_webview_browser_startup_slices,
               webview_app_jank_slices);

-- Select jank slices from all processes except system processes overlapping
-- WebView renderer scheduler slices
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIRTUAL TABLE webview_total_jank_slices
USING SPAN_JOIN(internal_webview_renderer_slices,
                webview_all_app_jank_slices);

-- Select jank slices from WebView processes overlapping WebView renderer
-- scheduler slices excluding WebView startup slices
-- @column id Unique idenitifier for this slice.
-- @column type The name of the "most-specific" child table containing this row.
-- @column ts timestamp of the start of the slice (in nanoseconds)
-- @column dur duration of the slice (in nanoseconds)
-- @column track_id Joinable with track.id
-- @column parent_id Joinable with slice.id
-- @column thread_instruction_count to the end of the slice.
-- @column thread_instruction_delta The change in value from
CREATE VIEW webview_janks_slices_without_startup AS
SELECT * FROM webview_jank_slices
WHERE id NOT IN (SELECT id FROM webview_browser_startup_jank_slices);

-- Summary for all types of janks
-- @column webview_janks janks in WebView apps that overlap with WebView renderer
-- @column webview_janks_without_startup same as above but excluding startup
-- @column webview_app_janks janks in WebView apps
-- @column webview_total_janks janks in all apps (except system) that overlap with WebView renderer
-- @column total_janks janks in all apps (except system)
CREATE VIEW webview_jank_approximation_summary AS
WITH wvj AS (SELECT COUNT(DISTINCT(id)) AS webview_janks
  FROM webview_jank_slices),
wvjwos AS (SELECT COUNT(DISTINCT(id))
  AS webview_janks_without_startup FROM webview_janks_slices_without_startup),
wvaj AS (SELECT COUNT(DISTINCT(id))
  AS webview_app_janks FROM webview_app_jank_slices),
wvtj AS (SELECT COUNT(DISTINCT(id)) AS webview_total_janks
  FROM webview_total_jank_slices),
tj AS (SELECT COUNT(DISTINCT(id))
  AS total_janks FROM webview_all_app_jank_slices)
SELECT *
from wvj, wvjwos, wvaj, wvtj, tj;
