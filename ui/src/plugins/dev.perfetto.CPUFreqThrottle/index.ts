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

import {SimpleCounterTrack} from '../../frontend/simple_counter_track';
import {Plugin, PluginContextTrace, PluginDescriptor} from '../../public';

// This is just an example plugin, used to prove that the plugin system works.
class CPUFreqThrottle implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace) {
    ctx.registerStaticTrack({
      uri: 'dev.perfetto.CPUFreqThrottle#freq',
      trackFactory: (trackCtx) => {
        return new SimpleCounterTrack(ctx.engine, trackCtx, {
          data: {
            sqlSource: `
              SELECT
                ts,
                value
              FROM counter
              JOIN cpu_counter_track
                ON counter.track_id = cpu_counter_track.id
              WHERE cpu_counter_track.name = 'cpufreq_throttle'
            `,
          },
          columns: {ts: 'ts', value: 'value'},
        });
      },
      displayName: 'Throttled Cpu Frequency',
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.CPUFreqThrottle',
  plugin: CPUFreqThrottle,
};
