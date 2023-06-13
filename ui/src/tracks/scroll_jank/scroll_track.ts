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
} from '../../common/state';
import {
  Columns,
  GenericSliceDetailsTab,
} from '../../frontend/generic_slice_details_tab';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {CustomSqlTrack} from '../custom_sql';

export {Data} from '../chrome_slices';

export class TopLevelScrollTrack extends CustomSqlTrack {
  static readonly kind = 'org.chromium.TopLevelScrolls.scrolls';

  static create(args: NewTrackArgs): Track {
    return new TopLevelScrollTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    await super.initSqlTable(tableName);
  }
}

export async function addTopLevelScrollTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const viewName = `view_${uuidv4().split('-').join('_')}_top_level_scrolls`;
  const viewDefSql =
      `CREATE VIEW ${viewName} AS ` + generateSqlWithInternalLayout({
        columns: [`printf("Scroll %s", CAST(id AS STRING)) AS name`, '*'],
        sourceTable: 'chrome_scrolls',
        orderByClause: 'ts',
      }) +
      `;`;

  await engine.query(`SELECT IMPORT('chrome.chrome_scrolls')`);
  await engine.query(viewDefSql);

  const columns: Columns = {};
  columns['id'] = {displayName: 'Scroll Id (gesture_scroll_id)'};
  columns['ts'] = {displayName: 'Start time'};
  columns['dur'] = {displayName: 'Duration'};

  const title = 'Current Chrome Scroll';

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: TopLevelScrollTrack.kind,
    trackSortKey: PrimaryTrackSortKey.ASYNC_SLICE_TRACK,
    name: 'Top Level Scrolls',
    config: {
      tableDefConfig: {
        sqlTableName: viewName,
      },
      detailsPanelConfig: {
        kind: GenericSliceDetailsTab.kind,
        config: {
          id: -1,  // arbitrary ID, as we don't know the slice just yet.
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
