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

import {NewTrackArgs, Track} from '../../frontend/track';
import {generateSqlWithInternalLayout} from '../../common/internal_layout_utils';
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {Engine} from '../../common/engine';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {v4 as uuidv4} from 'uuid';
import {BasicSqlObjectDetailsTab, Columns} from '../../frontend/basic_sql_object_details_tab';
import {CustomSqlTrack} from '../../frontend/custom_sql_track';

export class TopLevelJankTrack extends CustomSqlTrack {
  static readonly kind = 'org.chromium.ScrollJank.top_level_jank';
  createdModels = false;

  static create(args: NewTrackArgs): Track {
    return new TopLevelJankTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    await super.initSqlTable(tableName);
  }
}

export async function addTopLevelJankTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const columns : Columns = {};
  columns['name'] = {};
  columns['id'] = {displayName: 'Interval ID'};
  columns['ts'] = {displayName: 'Start Time'};
  columns['dur'] = {displayName: 'Duration'};

  const title = 'Scroll Jank Summary';

  const tableDefSql = `WITH janks_with_depth AS (` +
    generateSqlWithInternalLayout({
      columns: ['ts', 'dur', 'cause_of_jank AS name'],
      sourceTable: 'chrome_janky_event_latencies',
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
     )
     SELECT
       ROW_NUMBER() OVER(ORDER BY ts) AS id,
       *
     FROM unioned_data
    `;

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: TopLevelJankTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Jank Summary',
    config: {
      tableDefConfig: {
        imports: ['chrome.chrome_scroll_janks'],
        sql: tableDefSql,
      },
      detailsPanelConfig: {
        kind: BasicSqlObjectDetailsTab.kind,
        config: {
          id: -1, // arbitrary ID, as we don't know the slice just yet.
          sqlTableName: '',
          title: title,
          columns: columns,
        },
      },
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}

