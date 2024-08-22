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

import {LONG} from '../../trace_processor/query_result';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../frontend/simple_slice_track';
import {QUERY_STRINGS} from './query_strings';
import {TrackNode} from '../../public/workspace';

class InputEvents implements PerfettoPlugin {
  SQL_SOURCE: string = `
    SELECT
      readTime as ts,
      presentTime - readTime as dur,
      CONCAT(inputType, ' ', inputAction, ': ', processName, ' (', inputEventId, ')') as name
    FROM input_event_timelines
    `;

  async onTraceLoad(ctx: Trace): Promise<void> {
    const cnt = await(ctx.engine.query(`
      SELECT
        count(name) as cnt
      FROM slice
      WHERE name LIKE "%UnwantedInteractionBlocker::notifyMotion%"
    `));
    if (cnt.firstRow({cnt: LONG}).cnt == 0n) {
      return;
    }
 
    const config: SimpleSliceTrackConfig = {
      data: {
        sqlSource: this.SQL_SOURCE,
        columns: ['ts', 'dur', 'name'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: [],
    };
    for (const str of QUERY_STRINGS) {
      await ctx.engine.query(str);
    }
    const uri = 'com.google.android.clockwork.InputEvents#InputEventsTrack';
    const title = 'Input Events';
    ctx.tracks.registerTrack({
      uri,
      title: title,
      track: new SimpleSliceTrack(ctx.engine, {trackUri: uri}, config)
    });
    let node = new TrackNode(uri, title);
    node.sortOrder = -39;
    ctx.workspace.insertChildInOrder(node);
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'com.google.android.clockwork.InputEvents',
  plugin: InputEvents,
};
