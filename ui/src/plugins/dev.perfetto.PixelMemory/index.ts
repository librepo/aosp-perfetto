// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {Plugin, PluginContextTrace, PluginDescriptor} from '../../public';

import {addDebugCounterTrack} from '../../frontend/debug_tracks';

class PixelMemory implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.PixelMemory#ShowTotalMemory',
      name: 'Add tracks: show a process total memory',
      callback: async (pid) => {
        if (pid === undefined) {
          pid = prompt('Enter a process pid', '');
          if (pid === null) return;
        }
        const RSS_ALL = `
          DROP VIEW IF EXISTS target_process;

          CREATE VIEW target_process
          AS
          SELECT ${pid} AS target_pid;

          DROP VIEW IF EXISTS process_mem_rss_anon;

          CREATE VIEW process_mem_rss_anon
          AS
          SELECT
            c.value AS mem_rss_anon,
            c.ts,
            LEAD(ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
              OVER (PARTITION BY pct.name ORDER BY ts) - ts AS dur
          FROM counter c
          LEFT JOIN process_counter_track pct
            ON c.track_id = pct.id
          LEFT JOIN process p
            USING (upid)
          WHERE p.pid = (SELECT target_pid FROM target_process) AND pct.name = ('mem.rss.anon');

          DROP VIEW IF EXISTS process_mem_rss_file;

          CREATE VIEW process_mem_rss_file
          AS
          SELECT
            c.value AS mem_rss_file,
            c.ts,
            LEAD(ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
              OVER (PARTITION BY pct.name ORDER BY ts) - ts AS dur
          FROM counter c
          LEFT JOIN process_counter_track pct
            ON c.track_id = pct.id
          LEFT JOIN process p
            USING (upid)
          WHERE p.pid = (SELECT target_pid FROM target_process) AND pct.name = ('mem.rss.file');

          DROP VIEW IF EXISTS process_mem_rss_shmem;

          CREATE VIEW process_mem_rss_shmem
          AS
          SELECT
            c.value AS mem_rss_shmem,
            c.ts,
            LEAD(ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
              OVER (PARTITION BY pct.name ORDER BY ts) - ts AS dur
          FROM counter c
          LEFT JOIN process_counter_track pct
            ON c.track_id = pct.id
          LEFT JOIN process p
            USING (upid)
          WHERE p.pid = (SELECT target_pid FROM target_process) AND pct.name = ('mem.rss.shmem');

          DROP VIEW IF EXISTS process_mem_swap;

          CREATE VIEW process_mem_swap
          AS
          SELECT
            c.value AS mem_swap,
            c.ts,
            LEAD(ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
              OVER (PARTITION BY pct.name ORDER BY ts) - ts AS dur
          FROM counter c
          LEFT JOIN process_counter_track pct
            ON c.track_id = pct.id
          LEFT JOIN process p
            USING (upid)
          WHERE p.pid = (SELECT target_pid FROM target_process) AND pct.name = ('mem.swap');

          DROP VIEW IF EXISTS process_mem_gpu;

          CREATE VIEW process_mem_gpu
          AS
          SELECT
            c.value AS gpu_memory,
            c.ts,
            LEAD(ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
              OVER (PARTITION BY pct.name ORDER BY ts) - ts AS dur
          FROM counter c
          LEFT JOIN process_counter_track pct
            ON c.track_id = pct.id
          LEFT JOIN process p
            USING (upid)
          WHERE p.pid = (SELECT target_pid FROM target_process) AND pct.name = ('GPU Memory');

          DROP TABLE IF EXISTS process_mem_rss_anon_file;

          CREATE VIRTUAL TABLE process_mem_rss_anon_file
          USING
            SPAN_OUTER_JOIN(process_mem_rss_anon, process_mem_rss_file);

          DROP TABLE IF EXISTS process_mem_rss_anon_file_shmem;

          CREATE VIRTUAL TABLE process_mem_rss_anon_file_shmem
          USING
            SPAN_OUTER_JOIN(process_mem_rss_anon_file, process_mem_rss_shmem);

          DROP TABLE IF EXISTS process_mem_rss_anon_file_shmem_swap;

          CREATE VIRTUAL TABLE process_mem_rss_anon_file_shmem_swap
          USING
            SPAN_OUTER_JOIN(process_mem_rss_anon_file_shmem, process_mem_swap);

          DROP TABLE IF EXISTS process_mem_rss_anon_file_shmem_swap_gpu;

          CREATE VIRTUAL TABLE process_mem_rss_anon_file_shmem_swap_gpu
          USING
            SPAN_OUTER_JOIN(process_mem_rss_anon_file_shmem_swap, process_mem_gpu);
        `;
        await ctx.engine.query(RSS_ALL);
        await addDebugCounterTrack(
          {
            sqlSource: `
                SELECT
                  ts,
                  (mem_rss_anon + mem_rss_file + mem_rss_shmem + mem_swap + IFNULL(gpu_memory, 0)) AS value
                FROM process_mem_rss_anon_file_shmem_swap_gpu
            `,
            columns: ['ts', 'value'],
          },
          pid + '_rss_anon_file_swap_shmem_gpu',
          {ts: 'ts', value: 'value'},
        );
      },
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.PixelMemory',
  plugin: PixelMemory,
};
