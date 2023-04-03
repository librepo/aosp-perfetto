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

DROP VIEW IF EXISTS webview_processes;

-- Select all WebView processes
-- @column process_name process name
CREATE VIEW webview_processes AS
SELECT name AS process_name
FROM process
WHERE name IN ('com.google.android.gm',
  'com.google.android.googlequicksearchbox',
  'com.google.android.apps.searchlite',
  'com.google.android.apps.magazines');

DROP VIEW IF EXISTS webview_system_processes;

-- Select all system processes
-- @column process_name process name
CREATE VIEW webview_system_processes AS
SELECT name AS process_name
FROM process
WHERE name IN ('com.android.systemui',
  '/system/bin/surfaceflinger',
  'system_server');

DROP TABLE IF EXISTS webview_browser_startup_slices;

-- Select all slices related to startup
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE TABLE webview_browser_startup_slices AS
SELECT slice.id, slice.ts, slice.dur
FROM slice
WHERE name = 'WebViewChromium.init';

DROP TABLE IF EXISTS webview_renderer_slices;

-- Select all scheduler slices from WebView renderer processes
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE TABLE webview_renderer_slices AS
SELECT sched_slice.id as renderer_id, sched_slice.ts, sched_slice.dur
FROM sched_slice
JOIN thread
USING(utid)
JOIN process
USING (upid)
WHERE process.name GLOB '*webview*Sand*';

DROP TABLE IF EXISTS webview_all_self_jank_slices;

-- Select all jank slices
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE TABLE webview_all_self_jank_slices AS
SELECT process.name AS process_name,
  actual_frame_timeline_slice.id AS jank_id,
  actual_frame_timeline_slice.ts, actual_frame_timeline_slice.dur
FROM actual_frame_timeline_slice
JOIN process
  USING(upid)
WHERE jank_type NOT IN ('None', 'Buffer Stuffing')
  AND jank_tag = 'Self Jank';

DROP VIEW IF EXISTS webview_app_jank_slices;

-- Select all jank slices from WebView processes
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIEW webview_app_jank_slices AS
SELECT * FROM webview_all_self_jank_slices
WHERE process_name IN (SELECT process_name FROM webview_processes);

DROP VIEW IF EXISTS webview_all_app_jank_slices;

-- Select all jank slices from all processes except system processes
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIEW webview_all_app_jank_slices AS
SELECT * FROM webview_all_self_jank_slices
WHERE process_name NOT IN (SELECT process_name FROM webview_system_processes);

DROP TABLE IF EXISTS webview_jank_slices;

-- Select jank slices from WebView processes overlapping WebView renderer
-- scheduler slices
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIRTUAL TABLE webview_jank_slices
USING SPAN_JOIN(webview_renderer_slices,
                webview_app_jank_slices);

DROP TABLE IF EXISTS webview_browser_startup_jank_slices;

-- Select jank slices overlapping WebView startup slices
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIRTUAL TABLE webview_browser_startup_jank_slices
USING SPAN_JOIN(webview_browser_startup_slices,
               webview_app_jank_slices);

DROP TABLE IF EXISTS webview_total_jank_slices;

-- Select jank slices from all processes except system processes overlapping
-- WebView renderer scheduler slices
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIRTUAL TABLE webview_total_jank_slices
USING SPAN_JOIN(webview_renderer_slices,
                webview_all_app_jank_slices);

DROP VIEW IF EXISTS webview_janks_slices_without_startup;

-- Select jank slices from WebView processes overlapping WebView renderer
-- scheduler slices excluding WebView startup slices
-- @column id slice id
-- @column ts timestamp
-- @column dur duration
CREATE VIEW webview_janks_slices_without_startup AS
SELECT * FROM webview_jank_slices
WHERE jank_id NOT IN (SELECT jank_id FROM webview_browser_startup_jank_slices);

DROP VIEW IF EXISTS webview_jank_approximation_summary;

-- Summary for all types of janks
-- @column webview_janks janks in WebView apps that overlap with WebView renderer
-- @column webview_janks_without_startup same as above but excluding startup
-- @column webview_app_janks janks in WebView apps
-- @column webview_total_janks janks in all apps (except system) that overlap with WebView renderer
-- @column total_janks janks in all apps (except system)
CREATE VIEW webview_jank_approximation_summary AS
WITH wvj AS (SELECT COUNT(DISTINCT(jank_id)) AS webview_janks
  FROM webview_jank_slices),
wvjwos AS (SELECT COUNT(DISTINCT(jank_id))
  AS webview_janks_without_startup FROM webview_janks_slices_without_startup),
wvaj AS (SELECT COUNT(DISTINCT(jank_id))
  AS webview_app_janks FROM webview_app_jank_slices),
wvtj AS (SELECT COUNT(DISTINCT(jank_id)) AS webview_total_janks
  FROM webview_total_jank_slices),
tj AS (SELECT COUNT(DISTINCT(jank_id))
  AS total_janks FROM webview_all_app_jank_slices)
SELECT CASE WHEN wvaj.webview_app_janks > 0 THEN webview_janks ELSE NULL END AS webview_janks,
CASE WHEN wvaj.webview_app_janks > 0 THEN webview_janks_without_startup ELSE NULL END AS webview_janks_without_startup,
CASE WHEN wvaj.webview_app_janks > 0 THEN webview_app_janks ELSE NULL END AS webview_app_janks,
CASE WHEN wvaj.webview_app_janks > 0 THEN webview_total_janks ELSE NULL END AS webview_total_janks,
CASE WHEN wvaj.webview_app_janks > 0 THEN total_janks ELSE NULL END AS total_janks
from wvj, wvjwos, wvaj, wvtj, tj;
