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

import {addSqlTableTab} from '../../frontend/sql_table_tab_command';
import {sqlTableRegistry} from '../../frontend/widgets/sql/table/sql_table_registry';
import {
  PerfettoPlugin,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';

import {ActiveCPUCountTrack, CPUType} from './active_cpu_count';
import {RunnableThreadCountTrack} from './runnable_thread_count';
import {getSchedTable} from './table';

const GROUP_NAME = 'Scheduling Details';

class SchedPlugin implements PerfettoPlugin {
  async onTraceLoad(ctx: PluginContextTrace) {
    const runnableThreadCountUri = `/runnable_thread_count`;
    ctx.registerStaticTrack({
      uri: runnableThreadCountUri,
      title: 'Runnable thread count',
      groupName: GROUP_NAME,
      trackFactory: (trackCtx) =>
        new RunnableThreadCountTrack({
          engine: ctx.engine,
          uri: trackCtx.trackUri,
        }),
    });
    ctx.registerCommand({
      id: 'dev.perfetto.Sched.AddRunnableThreadCountTrackCommand',
      name: 'Add track: runnable thread count',
      callback: () => pinTrack(ctx, runnableThreadCountUri),
    });

    const uri = uriForActiveCPUCountTrack();
    const title = 'Active CPU count';
    ctx.registerStaticTrack({
      uri,
      title: title,
      groupName: GROUP_NAME,
      trackFactory: (trackCtx) => new ActiveCPUCountTrack(trackCtx, ctx.engine),
    });
    ctx.registerCommand({
      id: 'dev.perfetto.Sched.AddActiveCPUCountTrackCommand',
      name: 'Add track: active CPU count',
      callback: () => pinTrack(ctx, uri),
    });

    for (const cpuType of Object.values(CPUType)) {
      const uri = uriForActiveCPUCountTrack(cpuType);
      const title = `Active ${cpuType} CPU count`;
      ctx.registerStaticTrack({
        uri,
        title: title,
        groupName: GROUP_NAME,
        trackFactory: (trackCtx) =>
          new ActiveCPUCountTrack(trackCtx, ctx.engine, cpuType),
      });

      ctx.registerCommand({
        id: `dev.perfetto.Sched.AddActiveCPUCountTrackCommand.${cpuType}`,
        name: `Add track: active ${cpuType} CPU count`,
        callback: () => pinTrack(ctx, uri),
      });
    }

    sqlTableRegistry['sched'] = getSchedTable();
    ctx.registerCommand({
      id: 'perfetto.ShowTable.sched',
      name: 'Open table: sched',
      callback: () => {
        addSqlTableTab({
          table: getSchedTable(),
        });
      },
    });
  }
}

function uriForActiveCPUCountTrack(cpuType?: CPUType): string {
  const prefix = `/active_cpus`;
  if (cpuType !== undefined) {
    return `${prefix}_${cpuType}`;
  } else {
    return prefix;
  }
}

function pinTrack(ctx: PluginContextTrace, uri: string) {
  const workspace = ctx.timeline.workspace;
  const track = workspace.getTrackByUri(uri);
  track && workspace.pinTrack(track);
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.Sched',
  plugin: SchedPlugin,
};
