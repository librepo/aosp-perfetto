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
import {runQuery} from '../../common/queries';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {PLUGIN_TRACK_KIND} from '../../controller/track_decider';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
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

export interface GuidedSliceDetails {
  id: number;
  name: string;
  ts: time;
  dur: duration;
}

let count = 0;

export class GuidedDetailsTab extends BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'dev.perfetto.AndroidGuidedDetailsPanel';

  private sliceDetails?: GuidedSliceDetails;

  static create(args: NewBottomTabArgs): GuidedDetailsTab {
    return new GuidedDetailsTab(args);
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
    return m('.guided_panel', [
      m(Button, {
        label: 'Critical path',
        onclick: async () => {
          const sqlTableName = `__critical_path_${count++}`;
          await runQuery(
              `INCLUDE PERFETTO MODULE experimental.thread_executing_span;`,
              this.engine);
          await runQuery(
              `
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
                    FROM android_startup_threads
                    WHERE startup_id = ${this.sliceDetails?.id}
                      AND is_main_thread
                  ),
                  trace_start(),
                  trace_end()) cr
              JOIN thread USING(utid)
              JOIN process USING(upid)
              LEFT JOIN thread_track USING(utid)
            `,
              this.engine);
          globals.dispatch(Actions.addTrack({
            engineId: this.engine.engineId,
            kind: PLUGIN_TRACK_KIND,
            name: 'Critical Path',
            uri: 'dev.perfetto.AndroidGuided#CriticalPathTrack',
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
        },
      }),
    ]);
  }

  async getSliceDetails(engine: EngineProxy, id: number):
      Promise<GuidedSliceDetails|undefined> {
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

export class AndroidGuidedTrack extends
    CustomSqlTableSliceTrack<NamedSliceTrackTypes> {
  static readonly kind = 'dev.perfetto.AndroidGuided#Track';

  constructor(config: NewTrackArgs) {
    super(config);
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      sqlTableName: 'android_startups',
      columns: [
        'ts',
        'dur',
        'startup_id AS id',
        'printf("Startup%s: %s", IIF(startup_type IS NULL, "", " (" || startup_type || ")"), package) AS name',
      ],
    };
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    return {
      kind: GuidedDetailsTab.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Details',
      },
    };
  }
}

bottomTabRegistry.register(GuidedDetailsTab);
