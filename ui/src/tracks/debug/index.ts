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

import {exists} from '../../base/utils';
import {
  AddDebugCounterTrackParams,
  AddDebugTrackParams,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';

import {addDebugCounterTrack, DebugCounterTrack} from './counter_track';
import {addDebugSliceTrack, DebugTrackV2} from './slice_track';

export const DEBUG_SLICE_TRACK_URI = 'perfetto.DebugSlices';
export const DEBUG_COUNTER_TRACK_URI = 'perfetto.DebugCounter';

class DebugTrackPlugin implements Plugin {
  onActivate(_ctx: PluginContext): void {}

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerTrack({
      uri: DEBUG_SLICE_TRACK_URI,
      track: ({trackKey}) => new DebugTrackV2(ctx.engine, trackKey),
    });
    ctx.registerTrack({
      uri: DEBUG_COUNTER_TRACK_URI,
      track: ({trackKey}) => new DebugCounterTrack(ctx.engine, trackKey),
    });

    ctx.registerCommand({
      id: 'perfetto.DebugTracks#AddDebugSliceTrack',
      name: 'Add debug slice track',
      callback: async (paramsRaw?: AddDebugTrackParams) => {
        const params = maybePromptQuery(paramsRaw);
        if (!exists(params)) return;

        const {
          sql,
          ts = 'ts',
          dur = 'dur',
          name = 'name',
          title,
          args = {},
          columns,
        } = params;

        return await addDebugSliceTrack(
            ctx.engine,
            {sqlSource: sql, columns},
            title,
            {ts, dur, name},
            Object.keys(args));
      },
    });

    ctx.registerCommand({
      id: 'perfetto.DebugTracks#AddDebugCounterTrack',
      name: 'Add debug counter track',
      callback: async (paramsRaw?: AddDebugCounterTrackParams) => {
        const params = maybePromptQuery(paramsRaw);
        if (!exists(params)) return;

        const {
          sql,
          ts = 'ts',
          value = 'value',
          title,
          columns,
        } = params;

        return await addDebugCounterTrack(
            ctx.engine, {sqlSource: sql, columns}, title, {ts, value});
      },
    });
  }
}

function maybePromptQuery<T extends {sql: string, title: string}>(
    params: T|undefined): T|undefined {
  if (exists(params)) {
    return params;
  } else {
    const sql = prompt('Query');
    if (sql === null) {
      return undefined;
    }

    const title = prompt('Track title');
    if (title === null) {
      return undefined;
    }

    return {sql, title} as T;
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.DebugSlices',
  plugin: DebugTrackPlugin,
};
