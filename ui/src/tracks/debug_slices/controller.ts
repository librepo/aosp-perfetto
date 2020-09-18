// Copyright (C) 2020 The Android Open Source Project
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
import {iter, NUM_NULL, STR_NULL} from '../../common/query_iterator';
import {fromNs, toNs} from '../../common/time';
import {globals} from '../../controller/globals';
import {
  TrackController,
  trackControllerRegistry,
} from '../../controller/track_controller';

import {Config, Data, DEBUG_SLICE_TRACK_KIND} from './common';

class DebugSliceTrackController extends TrackController<Config, Data> {
  static readonly kind = DEBUG_SLICE_TRACK_KIND;

  async onBoundsChange(start: number, end: number, resolution: number):
      Promise<Data> {
    const rawResult = await this.query(
        'select id, name, ts, dur, depth from debug_slices where ' +
        `(ts + dur) >= ${toNs(start)} and ts <= ${toNs(end)}`);

    const numRows = rawResult.numRecords;
    const slices: Data = {
      start,
      end,
      resolution,
      length: numRows,
      strings: [],
      sliceIds: new Float64Array(numRows),
      starts: new Float64Array(numRows),
      ends: new Float64Array(numRows),
      depths: new Uint16Array(numRows),
      titles: new Uint16Array(numRows),
      isInstant: new Uint16Array(numRows),
    };

    const it = iter(
        {
          id: NUM_NULL,
          name: STR_NULL,
          ts: NUM_NULL,
          dur: NUM_NULL,
          depth: NUM_NULL
        },
        rawResult);
    const stringIndexes = new Map<string, number>();
    function internString(str: string) {
      let idx = stringIndexes.get(str);
      if (idx !== undefined) return idx;
      idx = slices.strings.length;
      slices.strings.push(str);
      stringIndexes.set(str, idx);
      return idx;
    }

    let i = 0;
    let maxDepth = 0;
    for (; it.valid(); it.next()) {
      const row = it.row;
      const sliceName = row.name ? row.name : '[null]';
      let sliceStart: number, sliceEnd: number;
      if (row.ts !== null && row.dur !== null) {
        sliceStart = row.ts;
        sliceEnd = row.ts + row.dur;
      } else {
        sliceStart = sliceEnd = -1;
      }
      slices.sliceIds[i] = row.id || 0;
      slices.starts[i] = fromNs(sliceStart);
      slices.ends[i] = fromNs(sliceEnd);
      const depth = row.depth || 0;
      maxDepth = Math.max(maxDepth, depth);
      slices.depths[i] = depth;
      slices.titles[i] = internString(sliceName);
      slices.isInstant[i] = 0;
      i++;
    }

    if (maxDepth !== this.config.maxDepth) {
      globals.dispatch(
          Actions.updateTrackConfig({id: this.trackId, config: {maxDepth}}));
    }

    return slices;
  }
}

trackControllerRegistry.register(DebugSliceTrackController);
