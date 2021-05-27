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
import {NUM_NULL, STR_NULL} from '../../common/query_iterator';
import {fromNs, toNs} from '../../common/time';
import {globals} from '../../controller/globals';
import {
  TrackController,
  trackControllerRegistry,
} from '../../controller/track_controller';

import {Config, Data, DEBUG_SLICE_TRACK_KIND} from './common';

class DebugSliceTrackController extends TrackController<Config, Data> {
  static readonly kind = DEBUG_SLICE_TRACK_KIND;

  async onReload() {
    const rawResult =
        await this.queryV2(`select max(depth) as maxDepth from debug_slices`);
    const row = rawResult.firstRow({maxDepth: NUM_NULL});
    const maxDepth = row.maxDepth || 1;
    globals.dispatch(
        Actions.updateTrackConfig({id: this.trackId, config: {maxDepth}}));
  }

  async onBoundsChange(start: number, end: number, resolution: number):
      Promise<Data> {
    const queryRes = await this.queryV2(`select id, name, ts,
        iif(dur = -1, (SELECT end_ts FROM trace_bounds) - ts, dur) as dur,
        depth from debug_slices where
        (ts + dur) >= ${toNs(start)} and ts <= ${toNs(end)}`);
    const numRows = queryRes.numRows();


    // const [idCol, nameCol, tsCol, durCol, depthCol] = rawResult.columns;
    // const idValues =  idCol.longValues! || idCol.doubleValues!;
    // const tsValues = tsCol.longValues! || tsCol.doubleValues!;
    // const durValues = durCol.longValues! || durCol.doubleValues!;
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
      isIncomplete: new Uint16Array(numRows),
    };

    const stringIndexes = new Map<string, number>();
    function internString(str: string) {
      let idx = stringIndexes.get(str);
      if (idx !== undefined) return idx;
      idx = slices.strings.length;
      slices.strings.push(str);
      stringIndexes.set(str, idx);
      return idx;
    }

    const it = queryRes.iter({
      id: NUM_NULL,
      name: STR_NULL,
      ts: NUM_NULL,
      dur: NUM_NULL,
      depth: NUM_NULL
    });
    for (let i = 0; it.valid(); it.next(), i++) {
      let sliceStart: number, sliceEnd: number;
      if (it.ts === null || it.dur === null) {
        sliceStart = sliceEnd = -1;
      } else {
        sliceStart = it.ts;
        sliceEnd = sliceStart + it.dur;
      }
      slices.sliceIds[i] = it.id === null ? -1 : it.id;
      slices.starts[i] = fromNs(sliceStart);
      slices.ends[i] = fromNs(sliceEnd);
      slices.depths[i] = it.depth === null ? 0 : it.depth;
      const sliceName = it.name === null ? '[null]' : it.name;
      slices.titles[i] = internString(sliceName);
      slices.isInstant[i] = 0;
      slices.isIncomplete[i] = 0;
    }

    return slices;
  }
}

trackControllerRegistry.register(DebugSliceTrackController);
