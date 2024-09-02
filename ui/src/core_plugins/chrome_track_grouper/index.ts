// Copyright (C) 2021 The Android Open Source Project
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
  PerfettoPlugin,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import {getMiscGlobalTracksGroup} from '../../public/standard_groups';
import {GroupNode} from '../../public/workspace';

/**
 * This plugin is responsible for grouping all the Chrome specific tracks that
 * come from generic counter/slice tracks (i.e. that are NOT added by specific
 * plugins like perfetto.ChromeScrollJank).
 */

const CHROME_TRACK_REGEX = new RegExp('^Chrome.*|^InputLatency::.*');

class ChromeTrackGrouper implements PerfettoPlugin {
  async onTraceReady(ctx: PluginContextTrace): Promise<void> {
    const workspace = ctx.timeline.workspace;
    const chromeGlobalTracks = new GroupNode('Chrome Global Tracks');
    for (const track of getMiscGlobalTracksGroup(workspace).children) {
      if (CHROME_TRACK_REGEX.test(track.displayName)) {
        chromeGlobalTracks.insertChildInOrder(track);
      }
    }
    if (chromeGlobalTracks.children.length > 0) {
      workspace.insertChildInOrder(chromeGlobalTracks);
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.ChromeTrackGrouper',
  plugin: ChromeTrackGrouper,
};
