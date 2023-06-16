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

import m from 'mithril';

import {ColumnType} from '../../common/query_result';
import {tpDurationFromSql, tpTimeFromSql} from '../../common/time';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {
  CustomTableSlice,
  customTableSliceRef,
  getSqlSlice,
} from '../../frontend/sql/custom_sql_slice';
import {asTPTimestamp} from '../../frontend/sql_types';
import {DetailsShell} from '../../frontend/widgets/details_shell';
import {Duration} from '../../frontend/widgets/duration';
import {GridLayout} from '../../frontend/widgets/grid_layout';
import {Section} from '../../frontend/widgets/section';
import {SqlRef} from '../../frontend/widgets/sql_ref';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {dictToTreeNodes, Tree, TreeNode} from '../../frontend/widgets/tree';
import {TopLevelEventLatencyTrack} from './top_level_janky_event_latencies';

export type TopLevelJankDetailsPanelConfig = GenericSliceDetailsTabConfig&{
  topLevelJankyLatenciesTrackId: string|number;
}

export class TopLevelJankDetailsPanel extends
    BottomTab<TopLevelJankDetailsPanelConfig> {
  static readonly kind = 'org.perfetto.TopLevelJankDetailsPanel';
  static title = 'Chrome Scroll Jank Summary';
  private eventLatencySliceDetails: CustomTableSlice[];

  data: {[key: string]: ColumnType}|undefined;

  static create(args: NewBottomTabArgs): TopLevelJankDetailsPanel {
    return new TopLevelJankDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.eventLatencySliceDetails = [];

    this.engine
        .query(`select * from ${this.config.sqlTableName} where id = ${
            this.config.id}`)
        .then((queryResult) => {
          this.data = queryResult.firstRow({});
          if (this.data['name'] !== 'Janky Frame Visible') {
            return;
          }

          const latencySliceIds = this.data['chrome_slice_ids'] as string;
          const sliceIds = latencySliceIds.split(',');
          const trackConfig =
              globals.state
                  .customSqlTableTracks[this.config
                                            .topLevelJankyLatenciesTrackId];
          for (const sliceId of sliceIds) {
            getSqlSlice(
                this.engine, Number.parseInt(sliceId), trackConfig.sqlTableName)
                .then(
                    (eventLatencySliceDetails: CustomTableSlice|undefined) => {
                      if (eventLatencySliceDetails) {
                        this.eventLatencySliceDetails.push(
                            eventLatencySliceDetails);
                      }
                    });
          }

          globals.rafScheduler.scheduleFullRedraw();
        });
  }

  viewTab() {
    if (this.data === undefined) {
      return m('h2', 'Loading');
    }

    const details = dictToTreeNodes({
      'Name': this.data['name'] as string,
      'Start time':
          m(Timestamp, {ts: asTPTimestamp(tpTimeFromSql(this.data['ts']))}),
      'Duration': m(Duration, {dur: tpDurationFromSql(this.data['dur'])}),
    });

    if (this.data['name'] === 'Janky Frame Visible') {
      for (const eventLatencySlice of this.eventLatencySliceDetails) {
        details.push(m(TreeNode, {
          left: customTableSliceRef(
              eventLatencySlice,
              `Chrome Input Event Latencies: ${
                  eventLatencySlice.customTableSliceSqlId}`,
              this.config.topLevelJankyLatenciesTrackId,
              TopLevelEventLatencyTrack.kind),
          right: '',
        }));
      }
    }

    return m(
        DetailsShell,
        {
          title: TopLevelJankDetailsPanel.title,
        },
        m(
            GridLayout,
            m(
                Section,
                {title: 'Details'},
                m(Tree, details),
                ),
            m(
                Section,
                {title: 'Metadata'},
                m(Tree, [m(TreeNode, {
                    left: 'SQL ID',
                    right: m(
                        SqlRef,
                        {table: this.config.sqlTableName, id: this.config.id}),
                  })]),
                ),
            ),
    );
  }

  getTitle(): string {
    return TopLevelJankDetailsPanel.title;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(TopLevelJankDetailsPanel);
