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
import {
  DatasetSliceTrack,
  flatDepthProvider,
} from '../../components/tracks/dataset_slice_track';
import {formatDuration} from '../../components/time_utils';

export function createThreadStateTrack(
  trace: Trace,
  uri: string,
  utid: number,
) {
  // This is an interesting track. We want to make all slices (including
  // sleeping/idle) to the aggregators, and even retain the ability to select
  // and show details about these slices. However, these slices should be
  // treated as 'background' and we don't want them to dominate the track to the
  // extend that the other slices are drowned out when zoomed right out. Similar
  // to the way a distant star is visible in the night sky despite the fact that
  // the star's disk has such a angular diameter would never see it were it not
  // glowing white hot.
  //
  // TODO(stevegolton): I wonder if we could provide a 'brightness' property to
  // slices somehow, which would prioritize showing those slices over 'dimmer'
  // slices in the mipmap calculation. Either that or we could do multiple
  // passes, rendering the dimmer ones first, then rendering the brighter slices
  // afterward.
  return new DatasetSliceTrack({
    trace,
    uri,
    dataset: new SourceDataset({
      schema: {
        id: NUM,
        ts: LONG,
        dur: LONG,
        cpu: NUM_NULL,
        state: STR,
        io_wait: NUM_NULL,
        utid: NUM,
      },
      src: 'thread_state',
      filter: {
        col: 'utid',
        eq: utid,
      },
    }),
    depthProvider: flatDepthProvider,
    rootTableName: 'thread_state',
    colorizer: (row) => {
      const title = getState(row);
      return colorForState(title);
    },
    sliceName: (row) => {
      // Don't show titles for sleeping/idle slices - this keeps these tracks
      // clean, but still allows the these slices to be clickable / selectable.
      if (['S', 'I'].includes(row.state)) return '';
      return getState(row);
    },
    tooltip: (row) => {
      // Always show the name of the slice on the tooltip
      const state = getState(row);
      return [`${state} - [${formatDuration(trace, row.dur)}]`];
    },
    detailsPanel: (row) => new ThreadStateDetailsPanel(trace, row.id),
  });
}

function getState(row: {io_wait: number | null; state: string}) {
  const ioWait = row.io_wait === null ? undefined : Boolean(row.io_wait);
  return translateState(row.state, ioWait);
}
