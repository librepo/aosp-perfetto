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

import {Duration} from '../../base/time';
import {
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';

import {
  ActiveCPUCountTrack,
  ActiveCPUCountTrackConfig,
  addActiveCPUCountTrack,
} from './active_cpu_count';
import {
  addCpuLoadTrack,
  AverageCPULoadTrack,
  AverageCPULoadTrackConfig,
} from './average_cpu_load';
import {
  addRunnableThreadCountTrack,
  RunnableThreadCountTrack,
} from './runnable_thread_count';

class SchedPlugin implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace<undefined>) {
    ctx.addTrack({
      uri: RunnableThreadCountTrack.kind,
      kind: RunnableThreadCountTrack.kind,
      displayName: '',
      track: (trackCtx) => new RunnableThreadCountTrack(
          {engine: ctx.engine, trackId: trackCtx.trackInstanceId}),
    });
    ctx.addTrack({
      uri: ActiveCPUCountTrack.kind,
      kind: ActiveCPUCountTrack.kind,
      displayName: '',
      track: (trackCtx) => {
        const store =
            trackCtx.mountStore((init) => init as ActiveCPUCountTrackConfig);
        const track = new ActiveCPUCountTrack(
            {engine: ctx.engine, trackId: trackCtx.trackInstanceId});
        track.config = store.state;
        return track;
      },
    });
    ctx.addTrack({
      uri: AverageCPULoadTrack.kind,
      kind: AverageCPULoadTrack.kind,
      displayName: '',
      track: (trackCtx) => {
        const store =
            trackCtx.mountStore((init) => init as AverageCPULoadTrackConfig);
        const track = new AverageCPULoadTrack(
            {engine: ctx.engine, trackId: trackCtx.trackInstanceId});
        track.config = store.state;
        return track;
      },
    });
  }

  onActivate(ctx: PluginContext): void {
    ctx.addCommand({
      id: 'dev.perfetto.Sched.AddRunnableThreadCountTrackCommand',
      name: 'Add runnable thread count track',
      callback: () => addRunnableThreadCountTrack(),
    });
    ctx.addCommand({
      id: 'dev.perfetto.Sched.AddActiveCPUCountTrackCommand',
      name: 'Add active CPU count track',
      callback: () => addActiveCPUCountTrack(),
    });
    for (const cpuType of ['big', 'little', 'mid']) {
      ctx.addCommand({
        id: `dev.perfetto.Sched.AddActiveCPUCountTrackCommand.${cpuType}`,
        name: `Add active ${cpuType} CPU count track`,
        callback: () => addActiveCPUCountTrack(cpuType),
      });
    }


    const cpuLoadPresets = {
      '1ms': Duration.fromMillis(1),
      '10ms': Duration.fromMillis(10),
      '100ms': Duration.fromMillis(100),
      '1s': Duration.fromSeconds(1),
      '5s': Duration.fromSeconds(5),
    };
    for (const [label, window] of Object.entries(cpuLoadPresets)) {
      ctx.addCommand({
        id: `dev.perfetto.Sched.AddActiveCPUCountTrackCommand.${label}`,
        name: `Add average CPU load (${label}) track`,
        callback: () => addCpuLoadTrack(label, window),
      });
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.Sched',
  plugin: SchedPlugin,
};
