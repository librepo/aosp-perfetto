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

import {v4 as uuidv4} from 'uuid';

import {Actions, AddTrackArgs} from '../../common/actions';
import {Engine} from '../../common/engine';
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {
  OnSliceClickArgs,
} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {Plugin, PluginContext, PluginInfo} from '../../public';

export {Data} from '../chrome_slices';

interface ScreenshotsTrackConfig {}

interface ScreenshotsTrackTypes extends NamedSliceTrackTypes {
  config: ScreenshotsTrackConfig;
}

class ScreenshotsTrack extends NamedSliceTrack<ScreenshotsTrackTypes> {
  static readonly kind = 'ScreenshotsTrack';
  static create(args: NewTrackArgs): Track {
    return new ScreenshotsTrack(args);
  }

  async initSqlTable(tableName: string) {
    await this.engine.query(`
  create view ${tableName} as
  select slice.*
  from slice
  join args USING(arg_set_id)
  where slice.name = 'Screenshot'
  and args.key = "debug.b64_img_data"
    `);
  }

  onSliceClick(args: OnSliceClickArgs<ScreenshotsTrackTypes['slice']>) {
    globals.makeSelection(Actions.selectScreenshotSlice({
      id: args.slice.id,
      trackId: this.trackId,

      // |table| here can be either 'slice' or 'annotation'. The
      // AnnotationSliceTrack overrides the onSliceClick and sets this to
      // 'annotation'
      table: 'slice',
    }));
  }
}

export type DecideTracksResult = {
  tracksToAdd: AddTrackArgs[],
};

export async function decideTracks(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };
  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: ScreenshotsTrack.kind,
    trackSortKey: PrimaryTrackSortKey.ASYNC_SLICE_TRACK,
    name: 'Screenshots',
    config: {},
    trackGroup: SCROLLING_TRACK_GROUP,
  });
  return result;
}

class ScreenshotsPlugin implements Plugin {
  onActivate(ctx: PluginContext): void {
    ctx.registerTrack(ScreenshotsTrack);
  }
}

export const plugin: PluginInfo = {
  pluginId: 'perfetto.Screenshots',
  plugin: ScreenshotsPlugin,
};
