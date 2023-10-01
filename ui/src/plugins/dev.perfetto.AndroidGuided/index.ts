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
  Plugin,
  PluginContext,
  PluginInfo,
  PrimaryTrackSortKey,
  TracePluginContext,
  TrackContext,
} from '../../public';

import {AndroidGuidedCriticalPathTrack} from './critical_path';
import {AndroidGuidedTrack} from './ui_events';

class AndroidGuidedPlugin implements Plugin {
  onActivate(_: PluginContext): void {}

  async onTraceLoad(ctx: TracePluginContext): Promise<void> {
    ctx.engine.query(`INCLUDE PERFETTO MODULE android.startup.startups;`);
    ctx.addTrack({
      uri: `dev.perfetto.AndroidGuided#Track`,
      displayName: 'Guided Track',
      trackFactory: (trackContext: TrackContext) => {
        return new AndroidGuidedTrack({
          trackId: trackContext.trackInstanceId,
          engine: ctx.engine,
        });
      },
    });
    ctx.addTrack({
      uri: `dev.perfetto.AndroidGuided#CriticalPathTrack`,
      displayName: 'Critical Path Track',
      trackFactory: (trackContext: TrackContext) => {
        return new AndroidGuidedCriticalPathTrack({
          trackId: trackContext.trackInstanceId,
          engine: ctx.engine,
        });
      },
    });
    ctx.suggestTrack({
      uri: 'dev.perfetto.AndroidGuided#Track',
      name: 'User Triggered Actions',
      sortKey: PrimaryTrackSortKey.DEBUG_SLICE_TRACK,
      config: {},
    });
  }
}

export const plugin: PluginInfo = {
  pluginId: 'dev.perfetto.AndroidGuidedPlugin',
  plugin: AndroidGuidedPlugin,
};
