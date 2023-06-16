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
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {
  GenericSliceDetailsTabConfigBase,
} from '../../frontend/generic_slice_details_tab';
import {NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {
  CustomSqlDetailsPanelConfig,
  CustomSqlTableDefConfig,
  CustomSqlTableSliceTrack,
} from '../custom_sql_table_slices';
import {
  TopLevelJankDetailsPanel,
} from './top_level_jank_details_panel';

interface TopLevelJankTrackTypes extends NamedSliceTrackTypes {
  config:
      {sqlTableName: string; topLevelJankyLatenciesTrackId: string | number;}
}

export class TopLevelJankTrack extends
    CustomSqlTableSliceTrack<TopLevelJankTrackTypes> {
  static readonly kind = 'org.chromium.ScrollJank.top_level_jank';

  static create(args: NewTrackArgs): Track {
    return new TopLevelJankTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      sqlTableName: this.config.sqlTableName,
    };
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    return {
      kind: TopLevelJankDetailsPanel.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Chrome Scroll Jank Summary',
        topLevelJankyLatenciesTrackId:
            this.config.topLevelJankyLatenciesTrackId,
      } as GenericSliceDetailsTabConfigBase,
    };
  }

  async initSqlTable(tableName: string) {
    await super.initSqlTable(tableName);
  }
}

export async function addTopLevelJankTrack(
    engine: Engine, id: string, jankyLatenciesTrackId: string):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const viewName =
      `view_${uuidv4().split('-').join('_')}_top_level_scrolls_jank_summary`;
  const viewDefSql = `CREATE VIEW ${viewName} AS 
      WITH unioned_data AS (
      SELECT
        "Scrolling: " || scroll_ids AS name,
        ts,
        dur,
        "" AS chrome_slice_ids
      FROM chrome_scrolling_intervals
      UNION ALL
      SELECT
        "Janky Frame Visible" AS name,
        ts,
        dur,
        chrome_slice_ids
      FROM chrome_scroll_jank_intervals_v3
     )
     SELECT
       ROW_NUMBER() OVER(ORDER BY ts) AS id,
       *
     FROM unioned_data;`;

  await engine.query(`SELECT IMPORT('chrome.chrome_scrolls')`);
  await engine.query(`SELECT IMPORT('chrome.chrome_scroll_janks')`);
  await engine.query(viewDefSql);

  result.tracksToAdd.push({
    id: id,
    engineId: engine.id,
    kind: TopLevelJankTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Chrome Scroll Jank Summary',
    config: {
      sqlTableName: viewName,
      topLevelJankyLatenciesTrackId: jankyLatenciesTrackId,
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
