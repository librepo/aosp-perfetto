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

import {HSLColor} from '../../common/color';
import {ColorScheme, makeColorScheme} from '../../common/colorizer';
import {
  NAMED_ROW,
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {SLICE_LAYOUT_FIT_CONTENT_DEFAULTS} from '../../frontend/slice_layout';
import {EngineProxy, Slice, STR_NULL} from '../../public';

const BLUE = new HSLColor('#03A9F4');         // Blue 500
const GREEN = new HSLColor('#4CAF50');        // Green 500
const YELLOW = new HSLColor('#FFEB3B');       // Yellow 500
const RED = new HSLColor('#FF5722');          // Red 500
const LIGHT_GREEN = new HSLColor('#C0D588');  // Light Green 500
const PINK = new HSLColor('#F515E0');         // Pink 500

export const ACTUAL_FRAME_ROW = {
  // Base columns (tsq, ts, dur, id, depth).
  ...NAMED_ROW,

  // Jank-specific columns.
  jankTag: STR_NULL,
  jankSeverityType: STR_NULL,
};
export type ActualFrameRow = typeof ACTUAL_FRAME_ROW;

export interface ActualFrameTrackTypes extends NamedSliceTrackTypes {
  row: ActualFrameRow;
}

export class ActualFramesTrack extends NamedSliceTrack<ActualFrameTrackTypes> {
  constructor(
      engine: EngineProxy, maxDepth: number, trackKey: string,
      private trackIds: number[]) {
    super({engine, trackKey});
    this.sliceLayout = {
      ...SLICE_LAYOUT_FIT_CONTENT_DEFAULTS,
      minDepth: maxDepth + 1,
    };
  }

  // This is used by the base class to call iter().
  getRowSpec() {
    return ACTUAL_FRAME_ROW;
  }

  getSqlSource(): string {
    return `
      SELECT
        s.ts as ts,
        s.dur as dur,
        s.layout_depth as depth,
        s.name as name,
        s.id as id,
        afs.jank_tag as jankTag,
        afs.jank_severity_type as jankSeverityType
      from experimental_slice_layout s
      join actual_frame_timeline_slice afs using(id)
      where
        filter_track_ids = '${this.trackIds.join(',')}'
    `;
  }

  rowToSlice(row: ActualFrameRow): Slice {
    const baseSlice = super.rowToSlice(row);
    return {
      ...baseSlice,
      colorScheme: getColorSchemeForJank(row.jankTag, row.jankSeverityType),
    };
  }
}

function getColorSchemeForJank(
    jankTag: string|null, jankSeverityType: string|null): ColorScheme {
  let color: HSLColor = PINK;
  switch (jankTag) {
    case 'Self Jank':
      color = RED;
      break;
    case 'Other Jank':
      color = YELLOW;
      break;
    case 'Dropped Frame':
      color = BLUE;
      break;
    case 'Buffer Stuffing':
    case 'SurfaceFlinger Stuffing':
      color = LIGHT_GREEN;
      break;
    case 'No Jank':
      color = GREEN;
      break;
    default:
      color = PINK;
  }

  if (jankSeverityType == 'Partial') {
    return makeColorScheme(color.lighten(10, 60).saturate(15));
  }

  return makeColorScheme(color);
}
