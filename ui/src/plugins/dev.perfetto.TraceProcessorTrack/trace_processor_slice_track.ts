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

import {BigintMath as BIMath} from '../../base/bigint_math';
import {clamp} from '../../base/math_utils';
import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';
import {TrackEventDetailsPanel} from '../../public/details_panel';
import {Trace} from '../../public/trace';
import {SourceDataset} from '../../trace_processor/dataset';
import {LONG, LONG_NULL, NUM, STR} from '../../trace_processor/query_result';

export function createTraceProcessorSliceTrack(
  trace: Trace,
  uri: string,
  maxDepth: number | undefined,
  trackIds: ReadonlyArray<number>,
  detailsPanel?: (row: {id: number}) => TrackEventDetailsPanel,
) {
  return new DatasetSliceTrack({
    trace,
    uri,
    dataset: new SourceDataset({
      schema: {
        id: NUM,
        ts: LONG,
        dur: LONG,
        name: STR,
        depth: NUM,
        thread_dur: LONG_NULL,
      },
      src: `
        select
          ifnull(name, '[null]') as name,
          *
        from slice
      `,
      filter: {
        col: 'track_id',
        in: trackIds,
      },
    }),
    initialMaxDepth: maxDepth,
    rootTableName: 'slice',
    depthProvider: getDepthProvider(trackIds),
    fillRatio: (row) => {
      if (row.dur > 0n && row.thread_dur !== null) {
        return clamp(BIMath.ratio(row.thread_dur, row.dur), 0, 1);
      } else {
        return 1;
      }
    },
    detailsPanel: detailsPanel ? (row) => detailsPanel(row) : undefined,
  });
}

function getDepthProvider(trackIds: ReadonlyArray<number>) {
  if (trackIds.length > 1) {
    return () => `
      select
        id,
        ts,
        dur,
        layout_depth as depth,
        ifnull(name, '[null]') as name,
        thread_dur as threadDur
      from experimental_slice_layout
      where filter_track_ids = '${trackIds.join(',')}'
    `;
  } else {
    return undefined;
  }
}
