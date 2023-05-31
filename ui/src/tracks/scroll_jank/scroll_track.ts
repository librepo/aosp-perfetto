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

import {v4 as uuidv4} from 'uuid';

import {Engine} from '../../common/engine';
import {
  generateSqlWithInternalLayout,
} from '../../common/internal_layout_utils';
import {
  PrimaryTrackSortKey,
  SCROLLING_TRACK_GROUP,
  Selection,
} from '../../common/state';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {CustomDataTrack} from '../custom_data';
import {Columns, CUSTOM_DETAILS_PANEL_TYPE} from '../../frontend/custom_details_panel';

export const TOP_LEVEL_SCROLL_KIND = 'TOP_LEVEL_SCROLL';

export {Data} from '../chrome_slices';

export async function addTopLevelScrollTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const columns : Columns = {};
  columns['id'] = {displayName: 'Scroll Id (gesture_scroll_id)'};
  columns['ts'] = {displayName: 'Start Time'};
  columns['dur'] = {displayName: 'duration'};

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: CustomDataTrack.kind,
    trackSortKey: PrimaryTrackSortKey.ASYNC_SLICE_TRACK,
    name: 'Top Level Scrolls',
    config: {
      track_type: TOP_LEVEL_SCROLL_KIND,
      tableDefSql: generateSqlWithInternalLayout({
        columns: [`printf("Scroll %s", CAST(id AS STRING)) AS name`, '*'],
        layoutParams: {ts: 'ts', dur: 'dur'},
        sourceTable: 'chrome_scrolls',
        orderByClause: 'ts',
      }),
      isSelectionHandledImpl: (selection: Selection, trackId?: string) => {
        if (selection.kind !== 'CUSTOM_DATA' ||
          selection.trackType !== TOP_LEVEL_SCROLL_KIND) {
          return false;
        }
        return selection.trackId === trackId;
      },
      detailsPanel: {
        detailsPanelKind: CUSTOM_DETAILS_PANEL_TYPE,
        title: 'Current Chrome Scroll',
        columns: columns,
      },
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
