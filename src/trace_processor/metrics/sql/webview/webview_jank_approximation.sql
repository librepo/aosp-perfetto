--
-- Copyright 2020 The Android Open Source Project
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

-- WebView is embedded in the hosting app's main process, which means it shares some threads
-- with the host app's work. We approximate WebView-related power usage
-- by selecting user slices that belong to WebView and estimating their power use
-- through the CPU time they consume at different core frequencies.
-- This file populates a summary table that can be used to produce metrics in different formats.

DROP TABLE IF EXISTS webview_processes;

CREATE TABLE webview_processes (process_name STRING);
INSERT INTO webview_processes (process_name)
VALUES
('com.google.android.gm'),
('com.google.android.googlequicksearchbox');

DROP TABLE IF EXISTS jank_slices;

CREATE TABLE jank_slices AS
SELECT actual_frame_timeline_slice.id AS jank_id,
  actual_frame_timeline_slice.ts, actual_frame_timeline_slice.dur 
FROM actual_frame_timeline_slice 
JOIN process
  ON process.upid = actual_frame_timeline_slice.upid
WHERE jank_type != 'None' 
  AND jank_tag = 'Self Jank'
  AND jank_type != 'Buffer Stuffing'
  AND process.name IN (SELECT process_name FROM webview_processes);

DROP TABLE IF EXISTS webview_renderer_slices;

-- Select all slices from WebView renderer processes
CREATE TABLE webview_renderer_slices AS
SELECT slice.id as renderer_id, slice.ts, slice.dur
FROM slice
JOIN thread_track
  ON slice.track_id = thread_track.id
JOIN process
  ON thread.upid = process.upid
JOIN thread
  ON thread_track.utid = thread.utid
WHERE process.name GLOB '*webview*Sand*';

DROP TABLE IF EXISTS webview_jank_slices;

CREATE VIRTUAL TABLE webview_jank_slices
USING SPAN_JOIN(webview_renderer_slices,
                jank_slices);

-- Output the percentage of janks potentially related to WebView
SELECT CAST(COUNT(DISTINCT(webview_jank_slices.jank_id)) AS real) / CAST(COUNT(jank_slices.jank_id) AS real) * 100
FROM webview_jank_slices
  JOIN jank_slices
ON webview_jank_slices.jank_id = jank_slices.jank_id;
