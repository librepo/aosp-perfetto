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

import {
  LONG,
  NUM,
  STR,
} from '../../common/plugin_api';
import {
  TPDuration,
  tpDurationFromSql,
  TPTime,
  tpTimeFromSql,
} from '../../common/time';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {asTPTimestamp} from '../../frontend/sql_types';
import {sqlValueToString} from '../../frontend/sql_utils';
import {DetailsShell} from '../../frontend/widgets/details_shell';
import {Duration} from '../../frontend/widgets/duration';
import {GridLayout} from '../../frontend/widgets/grid_layout';
import {Section} from '../../frontend/widgets/section';
import {SqlRef} from '../../frontend/widgets/sql_ref';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {dictToTreeNodes, Tree, TreeNode} from '../../frontend/widgets/tree';

import {TOP_LEVEL_SCROLLING_TYPE} from './scroll_jank_types';

// Generic query data each for any slice, regardless of type (scrolling vs jank
// duration).
interface Data {
  id: number;
  // The slice display name - the cause + subcause of jank.
  name: string;
  // The slice type - e.g. EventLatency
  type: string;
  // Timestamp of the beginning of this slice in nanoseconds.
  ts: TPTime;
  // Duration of this slice in nanoseconds.
  dur: TPDuration;
}

interface Scroll {
  id: number;
  ts: TPTime;
  dur: TPDuration;
  inputEventCount: number;
}

// Query data specific to scrolling slice types.
interface ScrollMetrics {
  scrolls: Scroll[];
}

export class TopLevelJankDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'org.perfetto.TopLevelJankDetailsPanel';

  data: Data|undefined;
  scrollMetrics: ScrollMetrics|undefined;

  static create(args: NewBottomTabArgs): TopLevelJankDetailsPanel {
    return new TopLevelJankDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loadData();
  }

  private async loadData() {
    const queryResult = await this.engine.query(`
        select
          id,
          name,
          type,
          ts,
          dur
        from ${this.config.sqlTableName} where id = ${this.config.id}`);

    const iter = queryResult.firstRow({
      id: NUM,
      name: STR,
      type: STR,
      ts: LONG,
      dur: LONG,
    });
    this.data = {
      id: iter.id,
      name: iter.name,
      type: iter.type,
      ts: iter.ts,
      dur: iter.dur,
    } as Data;

    if (this.data.type == TOP_LEVEL_SCROLLING_TYPE) {
      await this.collectScrollMetrics();
    }

    globals.rafScheduler.scheduleFullRedraw();
  }

  private async collectScrollMetrics() {
    if (this.data === undefined) {
      return;
    }

    // Most scrolls will have a valid start and end timestamp if they have both
    // InputLatency::GestureScrollBegin and InputLatency::GestureScrollEnd
    // events. However, if the scroll does not, we will default to using the
    // ts and dur fields to handle start/end times.
    const queryResult = await this.engine.query(`
      SELECT
        id,
        CASE
          WHEN scroll_start_ts >= 0 THEN scroll_start_ts
          ELSE ts
        END AS ts,
        dur,
        input_event_count AS inputEventCount
      FROM chrome_scrolls
      WHERE
        CASE
          WHEN scroll_start_ts >= 0 THEN scroll_start_ts
          ELSE ts
        END >= ${this.data.ts}
        AND
          CASE
            WHEN scroll_end_ts >= 0 THEN scroll_end_ts
            WHEN scroll_start_ts >= 0 THEN scroll_start_ts + dur
            ELSE ts + dur
          END <= ${this.data.ts + this.data.dur}`);

    const it = queryResult.iter({
      id: NUM,
      ts: LONG,
      dur: LONG,
      inputEventCount: NUM,
    });

    const scrolls: Scroll[] = [];
    for (; it.valid(); it.next()) {
      console.log('adding scroll');
      scrolls.push({
        id: it.id,
        ts: asTPTimestamp(it.ts),
        dur: tpDurationFromSql(it.dur),
        inputEventCount: it.inputEventCount,
      });
    }

    this.scrollMetrics = {scrolls: scrolls};
  }

  private renderScrollDictionary(scroll: Scroll|undefined): m.Child[] {
    if (scroll == undefined) {
      return dictToTreeNodes({'Status': 'Loading details'});
    }
    const scrollDict: {[key: string]: m.Child} = {
      'Scroll ID': scroll.id,
      'Start time': m(Timestamp, {ts: asTPTimestamp(tpTimeFromSql(scroll.ts))}),
      'Duration': m(Duration, {dur: tpDurationFromSql(scroll.dur)}),
      'Input Event Count': scroll.inputEventCount,
    };

    return dictToTreeNodes(scrollDict);
  }

  private renderMetricsDictionary(): m.Child[] {
    const metrics: {[key: string]: m.Child} = {};
    if (this.data !== undefined) {
      if (this.data.type == TOP_LEVEL_SCROLLING_TYPE &&
          this.scrollMetrics !== undefined) {
        for (let i = 0; i < this.scrollMetrics.scrolls.length; i++) {
          console.log('rendering');
          metrics[`Scroll[${i}]`] = m(
              Tree, this.renderScrollDictionary(this.scrollMetrics.scrolls[i]));
        }
      }
    }

    return dictToTreeNodes(metrics);
  }

  viewTab() {
    if (this.data === undefined ||
        (this.scrollMetrics === undefined &&
         this.data.type === TOP_LEVEL_SCROLLING_TYPE)) {
      return m('h2', 'Loading');
    }

    const details = dictToTreeNodes({
      'Slice': sqlValueToString(this.data.name),
      'Start time':
          m(Timestamp, {ts: asTPTimestamp(tpTimeFromSql(this.data.ts))}),
      'Duration': m(Duration, {dur: tpDurationFromSql(this.data.dur)}),
    });

    return m(
        DetailsShell,
        {
          title: this.getTitle(),
        },
        m(
            GridLayout,
            m(
                Section,
                {title: 'Details'},
                m(Tree, details),
                ),
            m(Section,
              {title: 'Metrics'},
              m(Tree, this.renderMetricsDictionary())),
            m(
                Section,
                {title: 'Metadata'},
                m(Tree, [m(TreeNode, {
                    left: 'SQL ID',
                    right:
                        m(SqlRef, {table: this.data.type, id: this.config.id}),
                  })]),
                ),
            ),
    );
  }

  getTitle(): string {
    return this.config.title;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(TopLevelJankDetailsPanel);
