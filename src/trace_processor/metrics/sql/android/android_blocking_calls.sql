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
--

INCLUDE PERFETTO MODULE android.slices;
INCLUDE PERFETTO MODULE android.binder;

DROP TABLE IF EXISTS all_main_thread_relevant_slices;
CREATE TABLE all_main_thread_relevant_slices AS
    SELECT
        android_standardize_slice_name(s.name) AS name,
        s.ts,
        s.track_id,
        s.dur,
        s.id,
        process.name AS process_name,
        thread.utid,
        process.upid
    FROM slice s
        JOIN thread_track ON s.track_id = thread_track.id
        JOIN thread USING (utid)
        JOIN process USING (upid)
    WHERE
        thread.is_main_thread AND (
               s.name = 'measure'
            OR s.name = 'layout'
            OR s.name = 'configChanged'
            OR s.name = 'animation'
            OR s.name = 'input'
            OR s.name = 'traversal'
            OR s.name = 'Contending for pthread mutex'
            OR s.name = 'postAndWait'
            OR s.name GLOB 'monitor contention with*'
            OR s.name GLOB 'SuspendThreadByThreadId*'
            OR s.name GLOB 'LoadApkAssetsFd*'
            OR s.name GLOB '*binder transaction*'
            OR s.name GLOB 'inflate*'
            OR s.name GLOB 'Lock contention on*'
            OR s.name GLOB 'android.os.Handler: kotlinx.coroutines*'
            OR s.name GLOB 'relayoutWindow*'
            OR s.name GLOB 'ImageDecoder#decode*'
            OR s.name GLOB 'NotificationStackScrollLayout#onMeasure'
            OR s.name GLOB 'ExpNotRow#*'
            OR s.name GLOB 'GC: Wait For*'
            OR (
                -- Some top level handler slices
                    s.depth = 0
                AND s.name NOT GLOB '*Choreographer*'
                AND s.name NOT GLOB '*Input*'
                AND s.name NOT GLOB '*input*'
                AND s.name NOT GLOB 'android.os.Handler: #*'
                AND (
                   -- Handler pattern heuristics
                      s.name GLOB '*Handler: *$*'
                   OR s.name GLOB '*.*.*: *$*'
                   OR s.name GLOB '*.*$*: #*'
                )
            )
        )
    UNION ALL
    SELECT
        name,
        ts,
        track_id,
        dur,
        id,
        process_name,
        utid,
        upid
    FROM (SELECT DISTINCT
             tx.aidl_name AS name,
             tx.client_ts AS ts,
             s.track_id,
             tx.client_dur AS dur,
             s.id,
             tx.client_process as process_name,
             tx.client_utid as utid,
             tx.client_upid as upid
         FROM android_binder_txns AS tx
                  JOIN slice AS s ON s.id = tx.binder_txn_id
         WHERE is_main_thread AND aidl_name IS NOT NULL AND is_sync = 1);
