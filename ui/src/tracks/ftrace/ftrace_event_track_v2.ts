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

import {colorForFtrace} from '../../common/colorizer';
import {globals} from '../../frontend/globals';
import {NamedRow, NamedSliceTrack} from '../../frontend/named_slice_track';
import {
  SLICE_LAYOUT_FLAT_DEFAULTS,
  SliceLayout,
} from '../../frontend/slice_layout';
import {NewTrackArgs} from '../../frontend/track';
import {Slice} from '../../public';

export class FtraceEventTrackV2 extends NamedSliceTrack {
  protected sliceLayout: SliceLayout = {
    ...SLICE_LAYOUT_FLAT_DEFAULTS,
    fixedHeight: 22,
    padding: 2,
  };

  constructor(args: NewTrackArgs, private cpu: number) {
    super(args);
  }

  getSqlSource(): string {
    const excludeList = Array.from(globals.state.ftraceFilter.excludedNames);
    const excludeListSql = excludeList.map((s) => `'${s}'`).join(',');

    return `select
      id,
      ts,
      0 as dur,
      0 as depth,
      ifnull(name, '') as name
    from ftrace_event
    where cpu = ${this.cpu} and name not in (${excludeListSql})`;
  }

  onUpdatedSlices(slices: Slice[]) {
    for (const slice of slices) {
      slice.isHighlighted = (slice === this.hoveredSlice);
    }
  }

  onSliceClick() {
    // Purposely override this function and do nothing.
  }

  rowToSlice(row: NamedRow): Slice {
    const baseSlice = super.rowToSlice(row);
    return {...baseSlice, colorScheme: colorForFtrace(row.name ?? '')};
  }

  protected drawInstantEvent(
      ctx: CanvasRenderingContext2D, x: number, y: number, h: number) {
    // Draw a diamond
    const sideLen = h / Math.sqrt(2);
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(Math.PI / 4);
    ctx.fillRect(0, 0, sideLen, sideLen);
    ctx.restore();
  }
}
