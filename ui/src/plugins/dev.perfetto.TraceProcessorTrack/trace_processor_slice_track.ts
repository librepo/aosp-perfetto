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
import {assertFalse} from '../../base/logging';
import {clamp} from '../../base/math_utils';
import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';
import {TrackEventDetailsPanel} from '../../public/details_panel';
import {Trace} from '../../public/trace';
import {SourceDataset} from '../../trace_processor/dataset';
import {LONG, LONG_NULL, NUM, STR} from '../../trace_processor/query_result';

const baseSchema = {
  id: NUM,
  ts: LONG,
  dur: LONG,
  name: STR,
  thread_dur: LONG_NULL,
  track_id: NUM,
};

export function createTraceProcessorSliceTrack(
  trace: Trace,
  uri: string,
  maxDepth: number | undefined,
  trackIds: ReadonlyArray<number>,
  detailsPanel?: (row: {id: number}) => TrackEventDetailsPanel,
) {
  function getDataset() {
    assertFalse(trackIds.length === 0);

    if (trackIds.length === 1) {
      return new SourceDataset({
        schema: {
          ...baseSchema,
          depth: NUM,
        },
        src: `SELECT *, ifnull(name, '[null]') as name FROM slice`,
        filter: {
          col: 'track_id',
          eq: trackIds[0],
        },
      });
    } else {
      // If we have multiple track ids, calculate the depth automatically
      return new SourceDataset({
        schema: baseSchema,
        src: `SELECT *, ifnull(name, '[null]') as name FROM slice`,
        filter: {
          col: 'track_id',
          in: trackIds,
        },
      });
    }
  }

  return new DatasetSliceTrack<typeof baseSchema>({
    trace,
    uri,
    initialMaxDepth: maxDepth,
    dataset: getDataset(),
    rootTableName: 'slice',
    fillRatio: (row) => {
      if (row.dur > 0n && row.thread_dur !== null) {
        return clamp(BIMath.ratio(row.thread_dur, row.dur), 0, 1);
      } else {
        return 1;
      }
    },
    detailsPanel,
  });
}
