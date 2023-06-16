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

import {Engine} from '../../common/engine';
import {
  PrimaryTrackSortKey,
  SCROLLING_TRACK_GROUP,
} from '../../common/state';
import {
  Columns,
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

import {EventLatencyTrack} from './event_latency_track';
import {
  JankyEventLatenciesDetailsPanel,
} from './janky_event_latencies_details_panel';

interface TopLevelEventLatencyTrackTypes extends NamedSliceTrackTypes {
  config: {
    eventLatencyTrackId: string|number; eventLatencyTrackKind: string;
    topLevelTrackId: string | number;
  }
}

export class TopLevelEventLatencyTrack extends
    CustomSqlTableSliceTrack<TopLevelEventLatencyTrackTypes> {
  static readonly kind = 'org.chromium.ScrollJank.top_level_event_latencies';
  displayColumns: Columns = {};

  static create(args: NewTrackArgs): Track {
    return new TopLevelEventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
    this.displayColumns['cause_of_jank'] = {displayName: 'Cause of Jank'};
    this.displayColumns['sub_cause_of_jank'] = {
      displayName: 'Sub-cause of Jank',
    };
    this.displayColumns['id'] = {displayName: 'Slice ID'};
    this.displayColumns['ts'] = {displayName: 'Start time'};
    this.displayColumns['dur'] = {displayName: 'Duration'};
    this.displayColumns['type'] = {displayName: 'Slice Type'};
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      columns: [
        'c.id',
        'c.ts',
        'c.dur',
        'c.track_id',
        'c.cause_of_jank || IIF(c.sub_cause_of_jank IS NOT NULL, "::" || c.sub_cause_of_jank, "") AS name',
        'c.cause_of_jank',
        'c.name AS type',
        'c.sub_cause_of_jank',
        'd.id AS janky_interval_id',
      ],
      sqlTableName: `chrome_janky_event_latencies_v3 c
            LEFT JOIN (SELECT id, chrome_slice_ids FROM chrome_scroll_jank_intervals_v3) d
            ON (
              d.chrome_slice_ids GLOB (CAST(c.id AS STRING)||',*')
              OR d.chrome_slice_ids GLOB ('*,'||CAST(c.id AS STRING)||',*')
              OR d.chrome_slice_ids GLOB ('*,'||CAST(c.id AS STRING))
              OR d.chrome_slice_ids = CAST(c.id AS STRING)
            )`,
    };
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    return {
      kind: JankyEventLatenciesDetailsPanel.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Chrome Scroll Jank Event Latency: Cause',
        columns: this.displayColumns,
        eventLatencyTrackId: this.config.eventLatencyTrackId,
        eventLatencyTrackKind: this.config.eventLatencyTrackKind,
        topLevelTrackId: this.config.topLevelTrackId,
      } as GenericSliceDetailsTabConfigBase,
    };
  }

  async initSqlTable(tableName: string) {
    super.initSqlTable(tableName);
  }
}

export async function addJankyLatenciesTrack(
    engine: Engine,
    id: string,
    eventLatencyTrackId: string,
    topLevelTrackId: string): Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  await engine.query(`SELECT IMPORT('chrome.chrome_scroll_janks');`);

  result.tracksToAdd.push({
    id: id,
    engineId: engine.id,
    kind: TopLevelEventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Chrome Scroll Jank Event Latencies',
    config: {
      eventLatencyTrackId: eventLatencyTrackId,
      eventLatencyTrackKind: EventLatencyTrack.kind,
      topLevelTrackId: topLevelTrackId,
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
