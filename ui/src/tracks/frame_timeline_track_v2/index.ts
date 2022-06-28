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

import {Color} from '../../common/colorizer';
import {STR_NULL} from '../../common/query_result';
import {Slice} from '../../frontend/slice';
import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

// TODO(hjd): It's not ideal to have plugins depending on other plugins (we
// could get into all kinds of version skew issues).
import {
  ASYNC_SLICE_ROW,
  AsyncSliceTrack,
  AsyncSliceTrackTypes,
} from '../async_slice_track_v2';

export const GREEN_500: Color = {
  c: 'green',
  h: 122,
  s: 39,
  l: 49,
};
export const BLUE_500: Color = {
  c: 'blue',
  h: 199,
  s: 98,
  l: 48,
};
export const YELLOW_500: Color = {
  c: 'yellow',
  h: 54,
  s: 100,
  l: 62,
};
export const RED_500: Color = {
  c: 'red',
  h: 14,
  s: 100,
  l: 57,
};
export const LIGHT_GREEN_500: Color = {
  c: 'green',
  h: 76,
  s: 48,
  l: 68,
};
export const PINK_500: Color = {
  c: 'pink',
  h: 306,
  s: 92,
  l: 52,
};

interface Config {
  maxDepth: number;
  trackIds: number[];
}

const ACTUAL_FRAME_SLICE_ROW = {
  // Base columns (tsq, ts, dur, id, depth).
  ...ASYNC_SLICE_ROW,

  // Impl-specific columns.
  jankTag: STR_NULL,
};
type ActualSliceFrameRow = typeof ACTUAL_FRAME_SLICE_ROW;

interface ActualFramesSliceTrackTypes extends AsyncSliceTrackTypes {
  row: ActualSliceFrameRow;
  config: Config;
}

export class ActualFramesSliceTrack extends
    AsyncSliceTrack<ActualFramesSliceTrackTypes> {
  static readonly kind: string = 'ActualFramesSliceTrackTypesV2';
  static create(args: NewTrackArgs) {
    return new ActualFramesSliceTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as select
    s.ts as ts,
    s.dur as dur,
    s.layout_depth as depth,
    s.name as name,
    s.id as id,
    afs.jank_tag as jankTag
  from experimental_slice_layout s
  join actual_frame_timeline_slice afs using(id)
  where filter_track_ids = '${this.config.trackIds.join(',')}';`;

    await this.engine.query(sql);
  }

  getRowSpec() {
    return ACTUAL_FRAME_SLICE_ROW;
  }

  rowToSlice(row: ActualSliceFrameRow): Slice {
    const slice = super.rowToSlice(row);
    switch (row.jankTag) {
      case 'Self Jank':
        slice.baseColor = RED_500;
        break;
      case 'Other Jank':
        slice.baseColor = YELLOW_500;
        break;
      case 'Dropped Frame':
        slice.baseColor = BLUE_500;
        break;
      case 'Buffer Stuffing':
        slice.baseColor = LIGHT_GREEN_500;
        break;
      case 'SurfaceFlinger Stuffing':
        slice.baseColor = LIGHT_GREEN_500;
        break;
      case 'No Jank':
        slice.baseColor = GREEN_500;
        break;
      default:
        slice.baseColor = PINK_500;
    }
    return slice;
  }
}

trackRegistry.register(ActualFramesSliceTrack);
