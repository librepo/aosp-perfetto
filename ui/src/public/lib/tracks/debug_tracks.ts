// Copyright (C) 2024 The Android Open Source Project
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

import {
  matchesSqlValue,
  sqlValueToReadableString,
} from '../../../trace_processor/sql_utils';
import {TrackNode} from '../../workspace';
import {Trace} from '../../trace';
import {
  createQuerySliceTrack,
  SliceColumns,
  SqlDataSource,
} from './query_slice_track';
import {CounterColumns, createQueryCounterTrack} from './query_counter_track';

let trackCounter = 0; // For reproducible ids.

export async function addPivotedTracks(
  trace: Trace,
  data: SqlDataSource,
  trackName: string,
  pivotColumn: string,
  createTrack: (
    trace: Trace,
    data: SqlDataSource,
    trackName: string,
  ) => Promise<void>,
) {
  const iter = (
    await trace.engine.query(`
    with all_vals as (${data.sqlSource})
    select DISTINCT ${pivotColumn} from all_vals
    order by ${pivotColumn}
  `)
  ).iter({});

  for (; iter.valid(); iter.next()) {
    await createTrack(
      trace,
      {
        sqlSource: `select * from
        (${data.sqlSource})
        where ${pivotColumn} ${matchesSqlValue(iter.get(pivotColumn))}`,
      },
      `${trackName.trim() || 'Pivot Track'}: ${sqlValueToReadableString(iter.get(pivotColumn))}`,
    );
  }
}

export interface DebugSliceTrackArgs {
  readonly trace: Trace;
  readonly data: SqlDataSource;
  readonly title?: string;
  readonly columns?: Partial<SliceColumns>;
  readonly argColumns?: string[];
}

// Adds a debug track immediately. Use createDebugSliceTrackActions() if you
// want to create many tracks at once.
export async function addDebugSliceTrack(args: DebugSliceTrackArgs) {
  const trace = args.trace;
  const cnt = trackCounter++;
  const uri = `debugSliceTrack/${cnt}`;
  const title = args.title?.trim() || `Debug Slice Track ${cnt}`;
  const track = await createQuerySliceTrack({...args, uri});
  trace.tracks.registerTrack({uri, title, track});
  const trackNode = new TrackNode({uri, title});
  trace.workspace.addChildFirst(trackNode);
  trackNode.pin();
}

export interface DebugCounterTrackArgs {
  readonly trace: Trace;
  readonly data: SqlDataSource;
  readonly title?: string;
  readonly columns?: Partial<CounterColumns>;
}

// Adds a debug track immediately. Use createDebugCounterTrackActions() if you
// want to create many tracks at once.
export async function addDebugCounterTrack(args: DebugCounterTrackArgs) {
  const trace = args.trace;
  const cnt = trackCounter++;
  const uri = `debugCounterTrack/${cnt}`;
  const title = args.title?.trim() || `Debug Counter Track ${cnt}`;
  const track = await createQueryCounterTrack({...args, uri});
  trace.tracks.registerTrack({uri, title, track});
  const trackNode = new TrackNode({uri, title});
  trace.workspace.addChildFirst(trackNode);
  trackNode.pin();
}
