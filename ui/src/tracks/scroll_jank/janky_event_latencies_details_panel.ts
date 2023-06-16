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

import {EngineProxy} from '../../common/engine';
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
  getCustomSqlSlice,
} from '../../frontend/sql/custom_sql_slice';
import {getSlice, SliceDetails, sliceRef} from '../../frontend/sql/slice';
import {asSliceSqlId, asTPTimestamp} from '../../frontend/sql_types';
import {DetailsShell} from '../../frontend/widgets/details_shell';
import {Duration} from '../../frontend/widgets/duration';
import {GridLayout} from '../../frontend/widgets/grid_layout';
import {Section} from '../../frontend/widgets/section';
import {SqlRef} from '../../frontend/widgets/sql_ref';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {dictToTreeNodes, Tree, TreeNode} from '../../frontend/widgets/tree';
import {exists} from '../../frontend/widgets/utils';

export type JankyEventLatenciesDetailsPanelConfig =
    GenericSliceDetailsTabConfig&{
  eventLatencyTrackId: string|number;
  eventLatencyTrackKind: string;
}

async function getSliceDetails(
    engine: EngineProxy, id: number): Promise<SliceDetails|undefined> {
  return getSlice(engine, asSliceSqlId(id));
}

export class JankyEventLatenciesDetailsPanel extends
    BottomTab<JankyEventLatenciesDetailsPanelConfig> {
  static readonly kind = 'org.perfetto.JankyEventLatenciesDetailsPanel';
  static title = 'Chrome Scroll Jank Event Latency: Cause';
  private sliceDetails?: SliceDetails;
  private eventLatencySliceDetails?: CustomTableSlice;

  data: {[key: string]: ColumnType}|undefined;

  static create(args: NewBottomTabArgs): JankyEventLatenciesDetailsPanel {
    return new JankyEventLatenciesDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine
        .query(`select * from ${this.config.sqlTableName} where id = ${
            this.config.id}`)
        .then((queryResult) => {
          this.data = queryResult.firstRow({});
          globals.rafScheduler.scheduleFullRedraw();
        });

    getSliceDetails(this.engine, this.config.id)
        .then(
            (sliceDetails: SliceDetails|undefined) => this.sliceDetails =
                sliceDetails);

    const eventLatencyTrackConfig =
        globals.state.customSqlTableTracks[this.config.eventLatencyTrackId];
    getCustomSqlSlice(
        this.engine, this.config.id, eventLatencyTrackConfig.sqlTableName)
        .then(
            (eventLatencySliceDetails: CustomTableSlice|undefined) =>
                this.eventLatencySliceDetails = eventLatencySliceDetails);
  }

  viewTab() {
    if (this.data === undefined) {
      return m('h2', 'Loading');
    }

    const details = dictToTreeNodes({
      'Cause of Jank': this.data['name'] as string,
      'Sub-cause of Jank': this.data['sub_cause_of_jank'] as string,
      'Slice ID': this.data['id'] as string,
      'Start time':
          m(Timestamp, {ts: asTPTimestamp(tpTimeFromSql(this.data['ts']))}),
      'Duration': m(Duration, {dur: tpDurationFromSql(this.data['dur'])}),
      'Slice Type': this.data['type'] as string,
    });

    if (exists(this.sliceDetails)) {
      details.push(m(TreeNode, {
        left: sliceRef(this.sliceDetails, 'Source Slice'),
        right: '',
      }));
      if (exists(this.eventLatencySliceDetails)) {
        details.push(m(TreeNode, {
          left: customTableSliceRef(
              this.eventLatencySliceDetails,
              'Input Event Latency Slice',
              this.config.eventLatencyTrackId,
              this.config.eventLatencyTrackKind,
              this.sliceDetails.sqlTrackId),
          right: '',
        }));
      }
    }

    // TODO(b/278844325): add links to the correct process/track for cause.

    return m(
        DetailsShell,
        {
          title: JankyEventLatenciesDetailsPanel.title,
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
    return JankyEventLatenciesDetailsPanel.title;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(JankyEventLatenciesDetailsPanel);
