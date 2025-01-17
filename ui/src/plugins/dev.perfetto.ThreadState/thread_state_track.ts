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

import {colorForState} from '../../components/colorizer';
import {LONG, NUM, NUM_NULL, STR} from '../../trace_processor/query_result';
import {translateState} from '../../components/sql_utils/thread_state';
import {ThreadStateDetailsPanel} from './thread_state_details_panel';
import {Trace} from '../../public/trace';
import {SourceDataset} from '../../trace_processor/dataset';
import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';

export function createThreadStateTrack(
  trace: Trace,
  uri: string,
  utid: number,
) {
  return new DatasetSliceTrack({
    trace,
    uri,
    dataset: new SourceDataset({
      schema: {
        id: NUM,
        ts: LONG,
        dur: LONG,
        depth: NUM,
        cpu: NUM_NULL,
        state: STR,
        io_wait: NUM_NULL,
        utid: NUM,
      },
      src: `
        SELECT
          *,
          0 AS depth
        FROM thread_state
      `,
      filter: {
        col: 'utid',
        eq: utid,
      },
    }),
    rootTableName: 'thread_state',
    colorizer: (row) => {
      const ioWait = row.io_wait === null ? undefined : Boolean(row.io_wait);
      const title = translateState(row.state, ioWait);
      return colorForState(title);
    },
    title: (row) => {
      const ioWait = row.io_wait === null ? undefined : Boolean(row.io_wait);
      // Don't show titles for sleeping/idle slices
      if (['S', 'I'].includes(row.state)) return '';
      return translateState(row.state, ioWait);
    },
    detailsPanel: (row) => new ThreadStateDetailsPanel(trace, row.id),
  });
}
