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

import {Actions} from '../../common/actions';
import {colorForState} from '../../common/colorizer';
import {NUM_NULL, STR} from '../../common/query_result';
import {translateState} from '../../common/thread_state';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';
import {
  BASE_SLICE_ROW,
  BaseSliceTrack,
  BaseSliceTrackTypes,
} from '../slice_track_common/base_slice_track';
import {Slice} from '../slice_track_common/slice';
import {SLICE_LAYOUT_FIXED_DEFAULTS} from '../slice_track_common/slice_layout';

import {THREAD_STATE_TRACK_KIND, ThreadStateTrackConfig} from './common';


const THREAD_STATE_ROW = {
  ...BASE_SLICE_ROW,

  // cpu: NUM,  // We don't seem to have ever used it it ^__^
  threadState: STR,
  ioWait: NUM_NULL,
};
type ThreadStateRow = typeof THREAD_STATE_ROW;


interface ThreadStateTrackTypes extends BaseSliceTrackTypes {
  row: ThreadStateRow;
  config: ThreadStateTrackConfig;
}

export class ThreadStateTrack extends BaseSliceTrack<ThreadStateTrackTypes> {
  static readonly kind: string = THREAD_STATE_TRACK_KIND;
  static create(args: NewTrackArgs) {
    return new ThreadStateTrack(args.trackId);
  }

  constructor(trackId: string) {
    super(trackId);
    this.selectionKinds = ['THREAD_STATE'];
    this.setSliceLayout({
      ...SLICE_LAYOUT_FIXED_DEFAULTS,
      fixedHeight: 24,
      padding: 4,
      singleDepth: true,
    });
  }

  getRowSpec() {
    return THREAD_STATE_ROW;
  }

  rowToSlice(row: ThreadStateRow): Slice {
    const slice = super.rowToSlice(row);
    const translatedState = translateState(row.threadState, !!row.ioWait);
    if (translatedState !== 'Sleeping') {
      slice.title = translatedState;
    } else {
      slice.title = '';
    }
    slice.color = slice.baseColor = colorForState(translatedState);
    // TODO emulate the "Don't display a slice for Task Dead.""
    // maybe we shoudl support undefined as a return value.
    // if (state === 'x') return undefined;
    return slice;
  }

  prepareSlices(_slices: Slice[]): void {
    // Do nothing, prevents the default highlighting behaviour. We don't want it
    // on thread state slices because: (1) it has a marginal value and steals
    // rendering time; (2) makes the "Sleeping" gaps stand out when moving the
    // mouse.
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as select
      ts,
      dur,
      ifnull(id, -1) as id,
      0 as depth,
      ifnull(state, 'NULL') as threadState,
      io_wait as ioWait
    from thread_state
      where utid = ${this.config.utid} and utid != 0
      and threadState != 'S'`;

    // TODO the old code was doing `group by tsq, state, ioWait` when querying
    // I am not sure that was necessary. Yeah I think it's fine actually.
    await this.engine.queryV2(sql);
  }

  onSliceClick(slice: Slice) {
    globals.makeSelection(
        Actions.selectThreadState({id: slice.id, trackId: this.trackState.id}));
  }
}

trackRegistry.register(ThreadStateTrack);
