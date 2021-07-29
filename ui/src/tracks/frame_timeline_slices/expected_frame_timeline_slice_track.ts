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

import {GREEN_500} from '../../common/colorizer';
import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';
import {AsyncSliceTrackTypes} from '../async_slices/async_slice_track';
import {Slice} from '../slice_track_common/base_slice_track';
import {
  NamedSliceRow,
  NamedSliceTrack,
} from '../slice_track_common/named_slice_track';

import {
  EXPECTED_FRAMES_SLICE_TRACK_KIND,
  FrameTimelineSliceTrackConfig
} from './common';

interface ExpectedFramesSliceTrackTypes extends AsyncSliceTrackTypes {
  config: FrameTimelineSliceTrackConfig;
}

export class ExpectedFramesSliceTrack extends
    NamedSliceTrack<ExpectedFramesSliceTrackTypes> {
  static readonly kind: string = EXPECTED_FRAMES_SLICE_TRACK_KIND;
  static create(args: NewTrackArgs) {
    return new ExpectedFramesSliceTrack(args.trackId);
  }

  constructor(trackId: string) {
    super(trackId);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as select
    ts, dur, layout_depth as depth, name, id
    from experimental_slice_layout
    where filter_track_ids = '${this.config.trackIds.join(',')}'`;

    await this.engine.queryV2(sql);
  }

  rowToSlice(row: NamedSliceRow): Slice {
    const slice = super.rowToSlice(row);
    slice.baseColor = GREEN_500;
    return slice;
  }

  // prepareSlices(slices: Slice[]): void {
  //   this.highlightHovererdAndSameTitle(slices);
  //   for(const slice of slices) {
  //     slice.baseColor = slice.color =
  //   }
  // }
}

trackRegistry.register(ExpectedFramesSliceTrack);
