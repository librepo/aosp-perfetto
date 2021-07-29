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

import * as m from 'mithril';

import {Actions} from '../../common/actions';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';
import {trackRegistry} from '../../frontend/track_registry';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes
} from '../slice_track_common/named_slice_track';
import {DEBUG_SLICE_TRACK_KIND} from './common';

// Nothign to extend really.
interface DebugSliceTrackTypes extends NamedSliceTrackTypes {}

export class DebugSliceTrack extends NamedSliceTrack<DebugSliceTrackTypes> {
  static readonly kind: string = DEBUG_SLICE_TRACK_KIND;
  static create(args: NewTrackArgs) {
    return new DebugSliceTrack(args.trackId);
  }

  constructor(trackId: string) {
    super(trackId);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as
    select
      ts,
      ifnull(dur, -1) as dur,
      ifnull(id, -1) as id,
      ifnull(depth, 0) as depth,
      ifnull(name, 'NULL') as name
    from debug_slices`;
    await this.engine.queryV2(sql);
  }


  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    const buttons: Array<m.Vnode<TrackButtonAttrs>> = [];
    buttons.push(m(TrackButton, {
      action: () => {
        globals.dispatch(Actions.requestTrackReload({}));
      },
      i: 'refresh',
      tooltip: 'Refresh tracks',
      showButton: true,
    }));
    buttons.push(m(TrackButton, {
      action: () => {
        globals.dispatch(Actions.removeDebugTrack({}));
      },
      i: 'close',
      tooltip: 'Close',
      showButton: true,
    }));
    return buttons;
  }
}

trackRegistry.register(DebugSliceTrack);
