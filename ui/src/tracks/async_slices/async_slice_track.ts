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

import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';
import {
  NAMED_SLICE_ROW,
  NamedSliceTrack,
  NamedSliceTrackTypes
} from '../slice_track_common/named_slice_track';

import {ASYNC_SLICE_TRACK_KIND, AsyncSliceTrackConfig} from './common';

export const ASYNC_SLICE_ROW = {
  ...NAMED_SLICE_ROW,
};
export type AsyncSliceRow = typeof ASYNC_SLICE_ROW;

export interface AsyncSliceTrackTypes extends NamedSliceTrackTypes {
  row: AsyncSliceRow;
  config: AsyncSliceTrackConfig;
}

export class AsyncSliceTrack<T extends AsyncSliceTrackTypes =
                                           AsyncSliceTrackTypes> extends
    NamedSliceTrack<T> {
  static readonly kind: string = ASYNC_SLICE_TRACK_KIND;
  static create(args: NewTrackArgs) {
    return new AsyncSliceTrack(args.trackId);
  }

  constructor(trackId: string) {
    super(trackId);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as
    select ts, dur, layout_depth as depth, name, id
    from experimental_slice_layout
    where filter_track_ids = '${this.config.trackIds.join(',')}'`;
    await this.engine.queryV2(sql);
  }
}

trackRegistry.register(AsyncSliceTrack);
