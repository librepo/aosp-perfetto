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

import {ColumnDef, Sorting} from '../../public/aggregation';
import {AreaSelection} from '../../public/selection';
import {Engine} from '../../trace_processor/engine';
import {AreaSelectionAggregator} from '../../public/selection';
import {impls, optimize, query} from '../../trace_processor/event_set_lite';
import {LONG, NUM, STR} from '../../trace_processor/query_result';

export class SliceSelectionAggregator implements AreaSelectionAggregator {
  readonly id = 'slice_aggregation';

  async createAggregateView(engine: Engine, area: AreaSelection) {
    // So here we wanna get a list of all track's event sets. Event sets
    // describe the columns and types in the table and provide some sql select
    // statement which can be used to produce said table.

    // Here, we wanna grab all the event sets from all tracks that support at
    // least a minimum set of columns, and combine them into one query. We
    // entrust EventSet to union them in the most optimal way possible.

    // The resultant table will contain at the very least the minimum set of
    // columns required by this aggregator, but it might also contain a bunch of
    // extra columns if they are all common amongst all event sets in the union.
    // This will eventually allow this guy to remove.

    const desiredSchema = {
      id: NUM,
      name: STR,
      ts: LONG,
      dur: LONG,
    };
    const validEventSets = area.tracks
      .map((t) => t.track.getEventSet?.())
      .filter((e) => e !== undefined)
      .filter((e) => impls(e, desiredSchema));
    const composite = optimize({union: validEventSets});
    await engine.query(`
      create or replace perfetto table ${this.id} as
      select
        name,
        sum(dur) AS total_dur,
        sum(dur)/count() as avg_dur,
        count() as occurrences
        from (${query(composite)})
      where
        ts + dur > ${area.start}
        and ts < ${area.end}
      group by name
    `);

    return true;
  }

  getTabName() {
    return 'Slices';
  }

  async getExtra() {}

  getDefaultSorting(): Sorting {
    return {column: 'total_dur', direction: 'DESC'};
  }

  getColumnDefinitions(): ColumnDef[] {
    return [
      {
        title: 'Name',
        kind: 'STRING',
        columnConstructor: Uint32Array,
        columnId: 'name',
      },
      {
        title: 'Wall duration (ms)',
        kind: 'TIMESTAMP_NS',
        columnConstructor: Float64Array,
        columnId: 'total_dur',
        sum: true,
      },
      {
        title: 'Avg Wall duration (ms)',
        kind: 'TIMESTAMP_NS',
        columnConstructor: Float64Array,
        columnId: 'avg_dur',
      },
      {
        title: 'Occurrences',
        kind: 'NUMBER',
        columnConstructor: Uint32Array,
        columnId: 'occurrences',
        sum: true,
      },
    ];
  }
}

// function getSelectedTrackSqlIds(area: AreaSelection): number[] {
//   const selectedTrackKeys: number[] = [];
//   for (const trackInfo of area.tracks) {
//     if (trackInfo?.tags?.kind === SLICE_TRACK_KIND) {
//       trackInfo.tags.trackIds &&
//         selectedTrackKeys.push(...trackInfo.tags.trackIds);
//     }
//   }
//   return selectedTrackKeys;
// }
