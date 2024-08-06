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

INCLUDE PERFETTO MODULE slices.with_context;

-- When started, each jank CUJ outputs an instant event with its name on its UI
-- thread (only on recent Android versions) e.g. J<CUJ_NAME>#UIThread.
-- This assumes that a CUJ in a single process is always in the same thread.
DROP TABLE IF EXISTS android_jank_cuj_ui_thread_from_instant;
CREATE PERFETTO TABLE android_jank_cuj_ui_thread_from_instant AS
SELECT
  cuj.cuj_id,
  -- It's important to also keep the upid as it might change if the process is
  -- restarted!
  --cuj.upid,
  -- Max in case there are multiple, but it should be always the same utid
  -- inside a process.
  MAX(thread_slice.utid) AS utid
FROM thread_slice
  JOIN android_jank_cuj cuj
    ON thread_slice.name = (cuj.cuj_slice_name || "#UIThread")
    AND thread_slice.upid = cuj.upid
WHERE thread_slice.dur = 0 -- instant event only
GROUP BY cuj.cuj_id;

-- This is for backward compatibility only: From the table with main thread name
-- override (not needed anymore in new android versions), generates a table
-- containing the utid for the ui thread of each CUJ.
DROP TABLE IF EXISTS android_jank_cuj_hardcoded_thread_names;
CREATE PERFETTO TABLE android_jank_cuj_hardcoded_thread_names AS
SELECT
  cuj.cuj_id,
  MAX(thread.utid) as utid
FROM thread
  JOIN android_jank_cuj cuj USING (upid)
  JOIN thread_track USING (utid)
  JOIN android_jank_cuj_param p USING (cuj_id)
WHERE p.main_thread_override = thread.name
GROUP BY cuj.cuj_id;

-- Uses both the deprecated android_jank_cuj_hardcoded_thread_names (for
-- compatibility reasons) and the instant events ui thread overrides.
-- Instant events for the UI thread always take precendence.
DROP TABLE IF EXISTS android_jank_cuj_main_thread_overrides;
CREATE PERFETTO TABLE android_jank_cuj_main_thread_overrides AS
SELECT
  cuj.cuj_id,
  COALESCE(i.utid, p.utid) AS main_thread_override
FROM android_jank_cuj cuj
  LEFT JOIN android_jank_cuj_hardcoded_thread_names p USING (cuj_id)
  LEFT JOIN android_jank_cuj_ui_thread_from_instant i USING (cuj_id);


DROP TABLE IF EXISTS android_jank_cuj_main_thread;
CREATE PERFETTO TABLE android_jank_cuj_main_thread AS
SELECT cuj_id, cuj.upid, utid, thread.name, thread_track.id AS track_id
FROM thread
JOIN android_jank_cuj cuj USING (upid)
JOIN thread_track USING (utid)
JOIN android_jank_cuj_main_thread_overrides p USING (cuj_id)
WHERE
  (p.main_thread_override IS NULL AND thread.is_main_thread)
  -- Some CUJs use a dedicated thread for Choreographer callbacks
  OR (p.main_thread_override = thread.utid);

CREATE OR REPLACE PERFETTO FUNCTION android_jank_cuj_app_thread(thread_name STRING)
RETURNS TABLE(cuj_id INT, upid INT, utid INT, name STRING, track_id INT) AS
SELECT
  cuj_id,
  cuj.upid,
  utid,
  thread.name,
  thread_track.id AS track_id
FROM thread
JOIN android_jank_cuj cuj USING (upid)
JOIN thread_track USING (utid)
WHERE thread.name = $thread_name;

DROP TABLE IF EXISTS android_jank_cuj_render_thread;
CREATE PERFETTO TABLE android_jank_cuj_render_thread AS
SELECT * FROM ANDROID_JANK_CUJ_APP_THREAD('RenderThread');

DROP TABLE IF EXISTS android_jank_cuj_gpu_completion_thread;
CREATE PERFETTO TABLE android_jank_cuj_gpu_completion_thread AS
SELECT * FROM ANDROID_JANK_CUJ_APP_THREAD('GPU completion');

DROP TABLE IF EXISTS android_jank_cuj_hwc_release_thread;
CREATE PERFETTO TABLE android_jank_cuj_hwc_release_thread AS
SELECT * FROM ANDROID_JANK_CUJ_APP_THREAD('HWC release');

DROP TABLE IF EXISTS android_jank_cuj_sf_process;
CREATE PERFETTO TABLE android_jank_cuj_sf_process AS
SELECT * FROM process
WHERE process.name = '/system/bin/surfaceflinger'
LIMIT 1;

DROP TABLE IF EXISTS android_jank_cuj_sf_main_thread;
CREATE PERFETTO TABLE android_jank_cuj_sf_main_thread AS
SELECT upid, utid, thread.name, thread_track.id AS track_id
FROM thread
JOIN android_jank_cuj_sf_process sf_process USING (upid)
JOIN thread_track USING (utid)
WHERE thread.is_main_thread;

CREATE OR REPLACE PERFETTO FUNCTION android_jank_cuj_sf_thread(thread_name STRING)
RETURNS TABLE(upid INT, utid INT, name STRING, track_id INT) AS
SELECT upid, utid, thread.name, thread_track.id AS track_id
FROM thread
JOIN android_jank_cuj_sf_process sf_process USING (upid)
JOIN thread_track USING (utid)
WHERE thread.name = $thread_name;

DROP TABLE IF EXISTS android_jank_cuj_sf_gpu_completion_thread;
CREATE PERFETTO TABLE android_jank_cuj_sf_gpu_completion_thread AS
SELECT * FROM ANDROID_JANK_CUJ_SF_THREAD('GPU completion');

DROP TABLE IF EXISTS android_jank_cuj_sf_render_engine_thread;
CREATE PERFETTO TABLE android_jank_cuj_sf_render_engine_thread AS
SELECT * FROM ANDROID_JANK_CUJ_SF_THREAD('RenderEngine');
