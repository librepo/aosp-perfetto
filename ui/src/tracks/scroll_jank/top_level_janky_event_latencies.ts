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

export class TopLevelEventLatencyTrack extends CustomSqlTrack {
  static readonly kind = 'org.chromium.ScrollJank.top_level_event_latencies';

  static create(args: NewTrackArgs): Track {
    return new TopLevelEventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    super.initSqlTable(tableName);
  }
}

export async function addJankyLatenciesTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const viewName =
      `view_${uuidv4().split('-').join('_')}_top_level_janky_event_latency`;
  const sql =
      `CREATE VIEW ${viewName} AS ` + generateSqlWithInternalLayout({
        columns: [
          'id',
          'ts',
          'dur',
          'track_id',
          'cause_of_jank || IIF(sub_cause_of_jank IS NOT NULL, "::" || sub_cause_of_jank, "") AS name',
          'cause_of_jank',
          'name AS type',
          'sub_cause_of_jank',
        ],
        sourceTable: 'chrome_janky_event_latencies_v2',
      }) +
      `;`;

  await engine.query(`SELECT IMPORT('chrome.chrome_scroll_janks');`);
  await engine.query(sql);

  const columns: Columns = {};
  columns['cause_of_jank'] = {displayName: 'Cause of Jank'};
  columns['sub_cause_of_jank'] = {displayName: 'Sub-cause of Jank'};
  columns['id'] = {displayName: 'Slice ID'};
  columns['ts'] = {displayName: 'Start time'};
  columns['dur'] = {displayName: 'Duration'};
  columns['type'] = {displayName: 'Slice Type'};


  const title = 'Scroll Jank Summary';

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: TopLevelEventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Janks',
    config: {
      tableDefConfig: {
        sqlTableName: viewName,
      },
      detailsPanelConfig: {
        kind: GenericSliceDetailsTab.kind,
        config: {
          id: -1,
          sqlTableName: viewName,
          title: title,
          columns: columns,
        },
      },
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
