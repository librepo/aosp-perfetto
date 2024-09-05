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
import {ThreadStateTrack} from '../../core_plugins/thread_state/thread_state_track';
import {GroupNode, TrackNode} from '../../public/workspace';

class TestPlugin implements PerfettoPlugin {
  async onTraceLoad(ctx: Trace): Promise<void> {
    const longTitle =
      'Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.';
    ctx.registerTrack({
      uri: '/test',
      title: longTitle,
      track: new ThreadStateTrack({uri: '/test', engine: ctx.engine}, 1),
    });
    ctx.timeline.workspace.appendChild(new TrackNode('/test', longTitle));
    const group = new GroupNode(longTitle);
    ctx.timeline.workspace.appendChild(group);
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
    group.appendChild(new TrackNode('/test', longTitle));
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'steve.TrackTitleTest',
  plugin: TestPlugin,
};
