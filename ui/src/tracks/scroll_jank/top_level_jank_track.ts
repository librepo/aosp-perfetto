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

import {generateSqlWithInternalLayout} from '../../common/internal_layout_utils';
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP, Selection} from '../../common/state';
import {Engine} from '../../common/engine';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {v4 as uuidv4} from 'uuid';
import {CustomDataTrack} from '../custom_data';
import {Columns, CUSTOM_DETAILS_PANEL_TYPE} from '../../frontend/custom_details_panel';

export const TOP_LEVEL_SCROLL_JANK_KIND = 'TOP_LEVEL_SCROLL_JANK';

export async function addTopLevelJankTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const columns : Columns = {};
  columns['name'] = {};
  columns['id'] = {displayName: 'Interval ID'};
  columns['ts'] = {displayName: 'Start Time'};
  columns['dur'] = {displayName: 'duration'};

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: CustomDataTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Jank Summary',
    config: {
      track_type: TOP_LEVEL_SCROLL_JANK_KIND,
      tableDefSql: `WITH janks_with_depth AS (` +
        generateSqlWithInternalLayout({
                  columns: ['ts', 'dur', 'cause_of_jank AS name'],
                  layoutParams: {ts: 'ts', dur: 'dur'},
                  sourceTable: 'chrome_janky_event_latencies',
          terminateStatement: false,
                }) + `), ` +
        `unioned_data AS (
          SELECT
            "Scrolling" AS name,
            ts,
            dur,
            0 AS depth
          FROM chrome_scrolling_intervals
          UNION ALL
          SELECT
            "Janky Scrolling Time" AS name,
            ts,
            dur,
            1 AS depth
          FROM chrome_scroll_jank_intervals
          UNION ALL
          SELECT
            name,
            ts,
            dur,
            depth + 2 AS depth
          FROM janks_with_depth
        )
        SELECT
          ROW_NUMBER() OVER(ORDER BY ts) AS id,
          *
        FROM unioned_data;`,
      isSelectionHandledImpl: (selection: Selection, trackId?: string) => {
        if (selection.kind !== 'CUSTOM_DATA' ||
          selection.trackType !== TOP_LEVEL_SCROLL_JANK_KIND) {
          return false;
        }
        return selection.trackId === trackId;
      },
      detailsPanel: {
        detailsPanelKind: CUSTOM_DETAILS_PANEL_TYPE,
        title: 'Scroll Jank Summary',
        columns: columns,
      },
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}

