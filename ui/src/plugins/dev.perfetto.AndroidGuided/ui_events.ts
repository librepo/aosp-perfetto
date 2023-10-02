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

import {duration, Time, time} from '../../base/time';
import {exists} from '../../base/utils';
import {Actions} from '../../common/actions';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {PLUGIN_TRACK_KIND} from '../../controller/track_decider';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
  GenericSliceDetailsTabConfigBase,
} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs} from '../../frontend/track';
import {EngineProxy, LONG, NUM, PrimaryTrackSortKey, STR} from '../../public';
import {
  CustomSqlDetailsPanelConfig,
  CustomSqlTableDefConfig,
  CustomSqlTableSliceTrack,
} from '../../tracks/custom_sql_table_slices';
import {Button} from '../../widgets/button';

import {AndroidGuidedCriticalPathTrack} from './critical_path';

export interface AndroidGuidedSliceDetails {
  id: number;
  name: string;
  ts: time;
  dur: duration;
}

let count = 0;

export interface AndroidGuidedUiEventsConfig extends CustomSqlTableDefConfig {
  criticalPathUtidLookupTable?: string,
}

export interface AndroidGuidedUiEventsTrackTypes extends NamedSliceTrackTypes {
  config: AndroidGuidedUiEventsConfig,
}

export interface AndroidGuidedUiEventsDetailPanelConfig extends
    CustomSqlDetailsPanelConfig {
  config: AndroidGuidedUiEventsTabConfigBase;
}

export class AndroidGuidedUiEventsTrack extends
    CustomSqlTableSliceTrack<AndroidGuidedUiEventsTrackTypes> {
  static readonly kind = 'dev.perfetto.AndroidGuided#UiEventsTrack';

  constructor(config: NewTrackArgs) {
    super(config);
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      sqlTableName: this.config.sqlTableName,
      columns: this.config.columns,
    };
  }

  getDetailsPanel(): AndroidGuidedUiEventsDetailPanelConfig {
    return {
      kind: AndroidGuidedUiEventsTab.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Details',
        criticalPathUtidLookupTable: this.config.criticalPathUtidLookupTable,
      },
    };
  }
}

export interface AndroidGuidedUiEventsTabConfigBase extends
    GenericSliceDetailsTabConfigBase {
  criticalPathUtidLookupTable?: string,
}

export type AndroidGuidedUiEventsTabConfig =
    AndroidGuidedUiEventsTabConfigBase&GenericSliceDetailsTabConfig;

export class AndroidGuidedUiEventsTab extends
    BottomTab<AndroidGuidedUiEventsTabConfig> {
  static readonly kind = 'dev.perfetto.AndroidGuided#UiEventsTab';

  private sliceDetails?: AndroidGuidedSliceDetails;

  static create(args: NewBottomTabArgs): AndroidGuidedUiEventsTab {
    return new AndroidGuidedUiEventsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.getSliceDetails(this.engine, this.config.id)
        .then((sliceDetails) => this.sliceDetails = sliceDetails);
  }

  renderTabCanvas() {}

  getTitle() {
    return this.config.title;
  }

  viewTab() {
    if (!exists(this.sliceDetails)) {
      return m('h2', 'Loading');
    }
    const children = [];
    if (exists(this.config.criticalPathUtidLookupTable)) {
      children.push(
          m(Button, {
            label: 'Critical path',
            onclick: () => this.click(),
          }),
      )
    }
    return m('.guided_panel', children);
  }

  async click() {
    const sqlTableName = `__critical_path_${count++}`;
    await this.engine.query(
        `INCLUDE PERFETTO MODULE experimental.thread_executing_span;`);
    await this.engine.query(`
          CREATE PERFETTO TABLE ${sqlTableName} AS
          SELECT
            cr.id,
            cr.utid,
            cr.ts,
            cr.dur,
            thread.name AS thread_name,
            thread.tid AS tid,
            thread_track.id AS thread_track_id,
            process.name AS process_name,
            'thread_state' AS table_name
          FROM
            experimental_thread_executing_span_critical_path(
              (
                SELECT utid
                FROM ${this.config.criticalPathUtidLookupTable}
                WHERE id = ${this.sliceDetails?.id}
              ),
              trace_start(),
              trace_end()) cr
          JOIN thread USING(utid)
          JOIN process USING(upid)
          LEFT JOIN thread_track USING(utid)
        `);
    globals.dispatch(Actions.addTrack({
      engineId: this.engine.engineId,
      kind: PLUGIN_TRACK_KIND,
      name: 'Critical Path',
      uri: AndroidGuidedCriticalPathTrack.kind,
      // TODO(hjd): Fix how sorting works. Plugins should expose
      // 'sort keys' which the user can use to choose a sort order.
      trackSortKey: PrimaryTrackSortKey.DEBUG_SLICE_TRACK,
      trackGroup: SCROLLING_TRACK_GROUP,
      config: {
        sqlTableName,
        columns: [
          'id',
          'utid',
          'ts',
          'dur',
          'thread_name AS name',
          'thread_name',
          'thread_track_id',
          'tid',
          'process_name',
          'table_name',
        ],
      },
    }));
  }

  async getSliceDetails(engine: EngineProxy, id: number):
      Promise<AndroidGuidedSliceDetails|undefined> {
    const query = await engine.query(
        `select * from ${this.config.sqlTableName} where id = ${id}`);
    const row = query.firstRow({
      ts: LONG,
      dur: LONG,
      id: NUM,
      name: STR,
      depth: NUM,
    });
    return {
      ts: Time.fromRaw(row.ts),
      dur: row.dur,
      id: row.id,
      name: row.name,
    };
  }
}

bottomTabRegistry.register(AndroidGuidedUiEventsTab);
