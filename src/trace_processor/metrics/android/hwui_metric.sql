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
--


-- TOP processes that have a RenderThread, sorted by CPU time on RT
CREATE VIEW hwui_processes AS
SELECT
  process.name as process_name,
  process.upid as process_upid,
  CAST(SUM(sched.dur) / 1e6 as INT64) as cpu_time_ms,
  thread.utid as RenderThreadId
FROM sched
INNER JOIN thread ON (thread.utid = sched.utid AND thread.name='RenderThread')
INNER JOIN process ON (process.upid = thread.upid)
GROUP BY process.name
ORDER BY cpu_time_ms DESC;

CREATE VIEW hwui_metric_output AS
SELECT HWUIProcesses(
  'process_info', (
    SELECT RepeatedField(
      ProcessRenderInfo(
        'process_name', process_name,
        'rt_cpu_time_ms', (
          SELECT CAST(SUM(sched.dur) / 1e6 as INT64) FROM sched
          WHERE sched.utid = RenderThreadId
        ),

        'draw_frame_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='DrawFrame'
        ),
        'draw_frame_max', (
          SELECT max(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='DrawFrame' AND slice.dur >= 0
        ),
        'draw_frame_min', (
          SELECT min(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='DrawFrame' AND slice.dur >= 0
        ),
        'draw_frame_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='DrawFrame' AND slice.dur >= 0
        ),

        'flush_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='flush commands'
        ),
        'flush_max', (
          SELECT max(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='flush commands' AND slice.dur >= 0
        ),
        'flush_min', (
          SELECT min(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='flush commands' AND slice.dur >= 0
        ),
        'flush_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='flush commands' AND slice.dur >= 0
        ),

        'prepareTree_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='prepareTree'
        ),
        'prepareTree_max', (
          SELECT max(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='prepareTree' AND slice.dur >= 0
        ),
        'prepareTree_min', (
          SELECT min(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='prepareTree' AND slice.dur >= 0
        ),
        'prepareTree_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='prepareTree' AND slice.dur >= 0
        ),

        'GPUCompletion_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name='GPU completion' AND thread.utid = thread_track.utid)
          WHERE slice.name LIKE 'waiting for GPU completion%'
        ),
        'GPUCompletion_max', (
          SELECT max(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name='GPU completion' AND thread.utid = thread_track.utid)
          WHERE slice.name LIKE 'waiting for GPU completion%' AND slice.dur >= 0
        ),
        'GPUCompletion_min', (
          SELECT min(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name='GPU completion' AND thread.utid = thread_track.utid)
          WHERE slice.name LIKE 'waiting for GPU completion%' AND slice.dur >= 0
        ),
        'GPUCompletion_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name='GPU completion' AND thread.utid = thread_track.utid)
          WHERE slice.name LIKE 'waiting for GPU completion%' AND slice.dur >= 0
        ),

        'UIRecord_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name=substr(process_name,-15) AND thread.utid = thread_track.utid)
          WHERE slice.name='Record View#draw()'
        ),
        'UIRecord_max', (
          SELECT max(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name=substr(process_name,-15) AND thread.utid = thread_track.utid)
          WHERE slice.name='Record View#draw()' AND slice.dur >= 0
        ),
        'UIRecord_min', (
          SELECT min(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name=substr(process_name,-15) AND thread.utid = thread_track.utid)
          WHERE slice.name='Record View#draw()' AND slice.dur >= 0
        ),
        'UIRecord_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          INNER JOIN thread ON (process_upid = thread.upid AND thread.name=substr(process_name,-15) AND thread.utid = thread_track.utid)
          WHERE slice.name='Record View#draw()' AND slice.dur >= 0
        ),

        'shaderCompile_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='shader_compile'
        ),
        'shaderCompile_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='shader_compile' AND slice.dur >= 0
        ),
        'cacheHit_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_hit'
        ),
        'cacheHit_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_hit' AND slice.dur >= 0
        ),
        'cacheMiss_count', (
          SELECT count(*) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_miss'
        ),
        'cacheMiss_avg', (
          SELECT avg(dur) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_miss' AND slice.dur >= 0
        ),
        'shaderCompile_time', (
          SELECT CAST(SUM(dur) as INT64) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='shader_compile' AND slice.dur >= 0
        ),
        'cacheHit_time', (
          SELECT CAST(SUM(dur) as INT64) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_hit' AND slice.dur >= 0
        ),
        'cacheMiss_time', (
          SELECT CAST(SUM(dur) as INT64) FROM slice
          INNER JOIN thread_track ON thread_track.id = slice.track_id
          WHERE thread_track.utid = RenderThreadId AND slice.name='cache_miss' AND slice.dur >= 0
        ),

        'GraphicsCPUMem_max', (
          SELECT CAST(max(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI CPU Memory' AND value >= 0
        ),

        'GraphicsCPUMem_min', (
          SELECT CAST(min(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI CPU Memory' AND value >= 0
        ),

        'GraphicsCPUMem_avg', (
          SELECT avg(value) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI CPU Memory' AND value >= 0
        ),

        'GraphicsGPUMem_max', (
          SELECT CAST(max(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI GPU Memory' AND value >= 0
        ),

        'GraphicsGPUMem_min', (
          SELECT CAST(min(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI GPU Memory' AND value >= 0
        ),

        'GraphicsGPUMem_avg', (
          SELECT avg(value) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI GPU Memory' AND value >= 0
        ),

        'TextureMem_max', (
          SELECT CAST(max(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI Texture Memory' AND value >= 0
        ),

        'TextureMem_min', (
          SELECT CAST(min(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI Texture Memory' AND value >= 0
        ),

        'TextureMem_avg', (
          SELECT avg(value) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI Texture Memory' AND value >= 0
        ),

        'AllMem_max', (
          SELECT CAST(max(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI All Memory' AND value >= 0
        ),

        'AllMem_min', (
          SELECT CAST(min(value) as INT64) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI All Memory' AND value >= 0
        ),

        'AllMem_avg', (
          SELECT avg(value) FROM counter
          INNER JOIN process_counter_track ON counter.track_id = process_counter_track.id
          WHERE process_counter_track.upid = process_upid AND name='HWUI All Memory' AND value >= 0
        )
      )
    )
    FROM hwui_processes
  )
);
