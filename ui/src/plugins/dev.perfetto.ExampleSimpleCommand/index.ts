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
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';

// This is just an example plugin, used to prove that the plugin system works.
class ExampleSimpleCommand implements Plugin {
  onActivate(ctx: PluginContext): void {
    ctx.registerCommand({
      id: 'dev.perfetto.ExampleSimpleCommand#LogHelloWorld',
      name: 'Log "Hello, world!"',
      callback: () => console.log('Hello, world!'),
    });
  }

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.ExampleSimpleCommand#AddDebugTrackForASlices',
      name: 'Add debug track showing all slices that start with the letter A',
      callback: () => {
        ctx.timeline.addDebugSliceTrack(
            'select ts, dur, name from slice where name like \'A%\'', {
              trackName: 'Slices that start with the letter A',
            });
      },
    });

    ctx.registerCommand({
      id: 'dev.perfetto.ExampleSimpleCommand#RemoveMyDebugTracks',
      name: 'Remove all example debug tracks added from this plugin',
      callback: () => {
          // ctx.timeline.removeTracksByPredicate(() => {});
      },
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.ExampleSimpleCommand',
  plugin: ExampleSimpleCommand,
};
