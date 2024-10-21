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

import {Trace} from '../../public/trace';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {TrackNode} from '../../public/workspace';

export interface ExampleGroupApi {
  addTrack(t: TrackNode): void;
}

class Plugin implements PerfettoPlugin {
  async onTraceLoad(ctx: Trace): Promise<void> {
    const trackGroup = new TrackNode({title: 'Example Group'});
    ctx.workspace.addChildInOrder(trackGroup);

    ctx.registerExtension('group', {
      addTrack: (track: TrackNode) => {
        trackGroup.addChildInOrder(track);
      },
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.ExampleGroups',
  plugin: Plugin,
};
