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
  CAST(SUM(sched.dur) / 1e6 as INT64) as rt_cpu_time_ms,
  thread.utid as RenderThreadId
FROM sched
INNER JOIN thread ON (thread.utid = sched.utid AND thread.name='RenderThread')
INNER JOIN process ON (process.upid = thread.upid)
GROUP BY process.name
ORDER BY rt_cpu_time_ms DESC;

CREATE VIEW hwui_DrawFrame AS
SELECT
  count(*) as draw_frame_count,
  max(dur) as draw_frame_max,
  min(dur) as draw_frame_min,
  avg(dur) as draw_frame_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='DrawFrame' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_FlushCommands AS
SELECT
  count(*) as flush_count,
  max(dur) as flush_max,
  min(dur) as flush_min,
  avg(dur) as flush_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='flush commands' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_PrepareTree AS
SELECT
  count(*) as prepareTree_count,
  max(dur) as prepareTree_max,
  min(dur) as prepareTree_min,
  avg(dur) as prepareTree_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='prepareTree' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_GPUCompletion AS
SELECT
  count(*) as GPUCompletion_count,
  max(dur) as GPUCompletion_max,
  min(dur) as GPUCompletion_min,
  avg(dur) as GPUCompletion_avg,
  thread.upid as process_upid
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
INNER JOIN thread ON (thread.name='GPU completion' AND thread.utid = thread_track.utid)
WHERE slice.name LIKE 'waiting for GPU completion%' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_UIRecord AS
SELECT
  count(*) as UIRecord_count,
  max(dur) as UIRecord_max,
  min(dur) as UIRecord_min,
  avg(dur) as UIRecord_avg,
  thread.upid as process_upid
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
INNER JOIN thread ON (thread.name=substr(process.name,-15) AND thread.utid = thread_track.utid)
INNER JOIN process ON (process.upid = thread.upid)
WHERE slice.name='Record View#draw()' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_shaderCompile AS
SELECT
  count(*) as shaderCompile_count,
  sum(dur) as shaderCompile_time,
  avg(dur) as shaderCompile_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='shader_compile' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_cacheHit AS
SELECT
  count(*) as cacheHit_count,
  sum(dur) as cacheHit_time,
  avg(dur) as cacheHit_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='cache_hit' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_cacheMiss AS
SELECT
  count(*) as cacheMiss_count,
  sum(dur) as cacheMiss_time,
  avg(dur) as cacheMiss_avg,
  thread_track.utid as RenderThreadId
FROM slice
INNER JOIN thread_track ON (thread_track.id = slice.track_id)
WHERE slice.name='cache_miss' AND slice.dur >= 0
GROUP BY thread_track.utid;

CREATE VIEW hwui_GraphicsCPUMem AS
SELECT
  max(value) as GraphicsCPUMem_max,
  min(value) as GraphicsCPUMem_min,
  avg(value) as GraphicsCPUMem_avg,
  process_counter_track.upid as process_upid
FROM counter
INNER JOIN process_counter_track ON (counter.track_id = process_counter_track.id)
WHERE name='HWUI CPU Memory' AND counter.value >= 0
GROUP BY process_counter_track.upid;

CREATE VIEW hwui_GraphicsGPUMem AS
SELECT
  max(value) as GraphicsGPUMem_max,
  min(value) as GraphicsGPUMem_min,
  avg(value) as GraphicsGPUMem_avg,
  process_counter_track.upid as process_upid
FROM counter
INNER JOIN process_counter_track ON (counter.track_id = process_counter_track.id)
WHERE name='HWUI GPU Memory' AND counter.value >= 0
GROUP BY process_counter_track.upid;

CREATE VIEW hwui_TextureMem AS
SELECT
  max(value) as TextureMem_max,
  min(value) as TextureMem_min,
  avg(value) as TextureMem_avg,
  process_counter_track.upid as process_upid
FROM counter
INNER JOIN process_counter_track ON (counter.track_id = process_counter_track.id)
WHERE name='HWUI Texture Memory' AND counter.value >= 0
GROUP BY process_counter_track.upid;

CREATE VIEW hwui_AllMem AS
SELECT
  max(value) as AllMem_max,
  min(value) as AllMem_min,
  avg(value) as AllMem_avg,
  process_counter_track.upid as process_upid
FROM counter
INNER JOIN process_counter_track ON (counter.track_id = process_counter_track.id)
WHERE name='HWUI All Memory' AND counter.value >= 0
GROUP BY process_counter_track.upid;

CREATE VIEW hwui_metric_output AS
SELECT HWUIProcesses(
  'process_info', (
    SELECT RepeatedField(
      ProcessRenderInfo(
        'process_name', process_name,
        'rt_cpu_time_ms', rt_cpu_time_ms,

        'draw_frame_count', hwui_DrawFrame.draw_frame_count,
        'draw_frame_max', hwui_DrawFrame.draw_frame_max,
        'draw_frame_min', hwui_DrawFrame.draw_frame_min,
        'draw_frame_avg', hwui_DrawFrame.draw_frame_avg,

        'flush_count', hwui_FlushCommands.flush_count,
        'flush_max', hwui_FlushCommands.flush_max,
        'flush_min', hwui_FlushCommands.flush_min,
        'flush_avg', hwui_FlushCommands.flush_avg,

        'prepareTree_count', hwui_PrepareTree.prepareTree_count,
        'prepareTree_max', hwui_PrepareTree.prepareTree_max,
        'prepareTree_min', hwui_PrepareTree.prepareTree_min,
        'prepareTree_avg', hwui_PrepareTree.prepareTree_avg,

        'GPUCompletion_count', hwui_GPUCompletion.GPUCompletion_count,
        'GPUCompletion_max', hwui_GPUCompletion.GPUCompletion_max,
        'GPUCompletion_min', hwui_GPUCompletion.GPUCompletion_min,
        'GPUCompletion_avg', hwui_GPUCompletion.GPUCompletion_avg,

        'UIRecord_count', hwui_UIRecord.UIRecord_count,
        'UIRecord_max', hwui_UIRecord.UIRecord_max,
        'UIRecord_min', hwui_UIRecord.UIRecord_min,
        'UIRecord_avg', hwui_UIRecord.UIRecord_avg,

        'shaderCompile_count', hwui_shaderCompile.shaderCompile_count,
        'shaderCompile_time', hwui_shaderCompile.shaderCompile_time,
        'shaderCompile_avg', hwui_shaderCompile.shaderCompile_avg,

        'cacheHit_count', hwui_cacheHit.cacheHit_count,
        'cacheHit_time', hwui_cacheHit.cacheHit_time,
        'cacheHit_avg', hwui_cacheHit.cacheHit_avg,

        'cacheMiss_count', hwui_cacheMiss.cacheMiss_count,
        'cacheMiss_time', hwui_cacheMiss.cacheMiss_time,
        'cacheMiss_avg', hwui_cacheMiss.cacheMiss_avg,

        'GraphicsCPUMem_max', CAST(hwui_GraphicsCPUMem.GraphicsCPUMem_max as INT64),
        'GraphicsCPUMem_min', CAST(hwui_GraphicsCPUMem.GraphicsCPUMem_min as INT64),
        'GraphicsCPUMem_avg', hwui_GraphicsCPUMem.GraphicsCPUMem_avg,

        'GraphicsGPUMem_max', CAST(hwui_GraphicsGPUMem.GraphicsGPUMem_max as INT64),
        'GraphicsGPUMem_min', CAST(hwui_GraphicsGPUMem.GraphicsGPUMem_min as INT64),
        'GraphicsGPUMem_avg', hwui_GraphicsGPUMem.GraphicsGPUMem_avg,

        'TextureMem_max', CAST(hwui_TextureMem.TextureMem_max as INT64),
        'TextureMem_min', CAST(hwui_TextureMem.TextureMem_min as INT64),
        'TextureMem_avg', hwui_TextureMem.TextureMem_avg,

        'AllMem_max', CAST(hwui_AllMem.AllMem_max as INT64),
        'AllMem_min', CAST(hwui_AllMem.AllMem_min as INT64),
        'AllMem_avg', hwui_AllMem.AllMem_avg
      )
    )
    FROM hwui_processes
    LEFT JOIN hwui_DrawFrame ON (hwui_DrawFrame.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_FlushCommands ON (hwui_FlushCommands.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_PrepareTree ON (hwui_PrepareTree.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_GPUCompletion ON (hwui_GPUCompletion.process_upid = hwui_processes.process_upid)
    LEFT JOIN hwui_UIRecord ON (hwui_UIRecord.process_upid = hwui_processes.process_upid)
    LEFT JOIN hwui_shaderCompile ON (hwui_shaderCompile.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_cacheHit ON (hwui_cacheHit.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_cacheMiss ON (hwui_cacheMiss.RenderThreadId = hwui_processes.RenderThreadId)
    LEFT JOIN hwui_GraphicsCPUMem ON (hwui_GraphicsCPUMem.process_upid = hwui_processes.process_upid)
    LEFT JOIN hwui_GraphicsGPUMem ON (hwui_GraphicsGPUMem.process_upid = hwui_processes.process_upid)
    LEFT JOIN hwui_TextureMem ON (hwui_TextureMem.process_upid = hwui_processes.process_upid)
    LEFT JOIN hwui_AllMem ON (hwui_AllMem.process_upid = hwui_processes.process_upid)
  )
);
