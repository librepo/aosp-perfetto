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

import {duration, Time, time} from '../../base/time';
import {exists} from '../../base/utils';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {LONG, NUM, STR, STR_NULL} from '../../trace_processor/query_result';
import {DetailsShell} from '../../widgets/details_shell';
import {DurationWidget} from '../../widgets/duration';
import {GridLayout, GridLayoutColumn} from '../../widgets/grid_layout';
import {Section} from '../../widgets/section';
import {SqlRef} from '../../widgets/sql_ref';
import {dictToTreeNodes, Tree} from '../../widgets/tree';

interface Data {
  startupId: number;
  eventName: string;
  ts: time;
  dur: duration;
  launchCause?: string;
}

export class StartupDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'org.perfetto.StartupDetailsPanel';
  private loaded = false;
  private data: Data|undefined;

  static create(args: NewBottomTabArgs): StartupDetailsPanel {
    return new StartupDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loadData();
  }

  private async loadData() {
    const queryResult = await this.engine.query(`
      SELECT
        id,
        name,
        ts,
        dur,
        launch_cause AS launchCause
      FROM chrome_startups
      WHERE id IN (
        SELECT DISTINCT 
          scoped_id 
        FROM ${this.config.sqlTableName} 
        WHERE id = ${this.config.id}
      );
    `);

    const iter = queryResult.firstRow({
      id: NUM,
      name: STR,
      ts: LONG,
      dur: LONG,
      launchCause: STR_NULL,
    });

    this.data = {
      startupId: iter.id,
      eventName: iter.name,
      ts: Time.fromRaw(iter.ts),
      dur: iter.dur,
    };

    if (iter.launchCause) {
      this.data.launchCause = iter.launchCause;
    }

    this.loaded = true;
  }

  private getDetailsDictionary() {
    const details: {[key: string]: m.Child} = {};
    if (exists(this.data)) {
      details['Activity ID'] = this.data.startupId;
      details['Startup Event'] = this.data.eventName;
      details['Startup Timestamp'] = m(Timestamp, {ts: this.data.ts});
      details['Duration to First Visible Content'] = m(DurationWidget, {dur: this.data.dur});
      if (this.data.launchCause) {
        details['Launch Cause'] = this.data.launchCause;
      }
      details['SQL ID'] =
          m(SqlRef, {table: 'chrome_startups', id: this.data.startupId});
    }
    return details;
  }

  viewTab() {
    if (this.isLoading()) {
      return m('h2', 'Loading');
    }

    return m(
        DetailsShell,
        {
          title: this.getTitle(),
        },
        m(GridLayout,
          m(
              GridLayoutColumn,
              m(
                  Section,
                  {title: 'Details'},
                  m(Tree, dictToTreeNodes(this.getDetailsDictionary())),
                  ),
              )));
  }

  getTitle(): string {
    return this.config.title;
  }

  isLoading() {
    return !this.loaded;
  }
}

bottomTabRegistry.register(StartupDetailsPanel);
