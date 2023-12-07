// Copyright (C) 2023 The Android Open Source Project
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

import {
  MetricVisualisation,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import {addDebugSliceTrack} from '../../tracks/debug/slice_track';

const TARGET_THREAD_RUNTIME_IPC = `
SELECT
  ts,
  0 AS dur,
  EXTRACT_ARG(arg_set_id, 'prev_pid') AS tid,
  EXTRACT_ARG(arg_set_id, 'inst') / (EXTRACT_ARG(arg_set_id, 'cyc') * 1.0) AS ipc
FROM ftrace_event
WHERE 
  name = 'sched_switch_with_ctrs'
  AND tid = 31609`;

class AndroidPerfTraceCounters implements Plugin {

  onActivate(_: PluginContext): void {}

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.AndroidPerfTraceCounters#ThreadIPC',
      name: 'Add a specific thread thread ipc slices',
      callback: async (tid) => {
        if (tid === undefined) {
          tid = prompt('Enter a thread tid', '');
          if (tid === null) return;
        }
        
        await addDebugSliceTrack(
          ctx.engine,
          {
            sqlSource: `
            SELECT
              ts,
              0 AS dur,
              EXTRACT_ARG(arg_set_id, 'prev_pid') AS tid,
              EXTRACT_ARG(arg_set_id, 'inst') / (EXTRACT_ARG(arg_set_id, 'cyc') * 1.0) AS ipc
            FROM ftrace_event
            WHERE 
              name = 'sched_switch_with_ctrs'
              AND tid = ${tid}`,
          },
          tid || 'Rutime IPC',
          {ts: 'ts', dur: 'dur', name: 'ipc'},
          [],
        );
        ctx.tabs.openQuery(
            TARGET_THREAD_RUNTIME_IPC, 'target thread ipc statistic');
      },
    });
  }

  async onTraceUnload(_: PluginContextTrace): Promise<void> {
    //
  }

  onDeactivate(_: PluginContext): void {
    //
  }

  metricVisualisations(_: PluginContextTrace): MetricVisualisation[] {
    return [];
  }
}

export const plugin: PluginDescriptor = {
  // SKELETON: Update pluginId to match the directory of the plugin.
  pluginId: 'dev.perfetto.AndroidPerfTraceCounters',
  plugin: AndroidPerfTraceCounters,
};
