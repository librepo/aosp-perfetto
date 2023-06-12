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
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {CustomSqlTrack} from '../custom_sql';
import {
  NamedSliceTrackTypes,
  onNamedSliceClick,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';

export class EventLatencyTrack extends CustomSqlTrack {
  static readonly kind = 'org.chromium.ScrollJank.event_latencies';

  static create(args: NewTrackArgs): Track {
    return new EventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    await super.initSqlTable(tableName);
  }

  onSliceClick(args: OnSliceClickArgs<NamedSliceTrackTypes['slice']>) {
    onNamedSliceClick(args, this.trackId);
  }
}

export async function addLatenciesTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  const viewName = `view_${uuidv4().split('-').join('_')}_top_janky_latencies_v2`;
  const viewDefSql =
      `CREATE VIEW ${viewName} AS ` + generateSqlWithInternalLayout({
        columns: ['id', 'ts', 'dur', 'track_id', 'cause_of_jank AS name'],
        sourceTable: 'chrome_janky_event_latencies_v2',
      }) +
      `;`;

  await engine.query(`SELECT IMPORT('chrome.chrome_scroll_janks')`);
  await engine.query(viewDefSql);

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: EventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Janks',
    config: {
      tableDefConfig: {
        sqlTableName: viewName,
      },
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
