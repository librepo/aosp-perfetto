// Copyright (C) 2024 The Android Open Source Project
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

import {Upid} from '../trace_processor/sql_utils/core_types';
import {BottomTab, NewBottomTabArgs} from './bottom_tab';
import {Details, DetailsSchema} from './widgets/sql/details/details';
import {wellKnownTypes} from './widgets/sql/details/well_known_types';
import {DetailsShell} from '../widgets/details_shell';
import {GridLayout, GridLayoutColumn} from '../widgets/grid_layout';

import d = DetailsSchema;
import {Section} from '../widgets/section';

interface ProcessDetailsTabConfig {
  upid: Upid;
  // TODO(altimin): Ideally, we would not require the pid to be passed in, but fetch it from the underlying data instead.
  // However, currently we can't easily extract this data from SqlDetails, and the only place that is using it is
  // `renderProcessRef`, which already has `ProcessInfo` available.
  pid?: number;
}

export class ProcessDetailsTab extends BottomTab<ProcessDetailsTabConfig> {
  private data: Details;

  constructor(args: NewBottomTabArgs<ProcessDetailsTabConfig>) {
    super(args);

    this.data = new Details(
      this.engine,
      'process',
      args.config.upid,
      {
        'pid': d.Value('pid'),
        'Name': d.Value('name'),
        'Start time': d.Timestamp('start_ts', {skipIfNull: true}),
        'End time': d.Timestamp('end_ts', {skipIfNull: true}),
        'Parent process': d.SqlIdRef('process', 'parent_upid', {
          skipIfNull: true,
        }),
        'User ID': d.Value('uid', {skipIfNull: true}),
        'Android app ID': d.Value('android_appid', {skipIfNull: true}),
        'Command line': d.Value('cmdline', {skipIfNull: true}),
        'Machine id': d.Value('machine_id', {skipIfNull: true}),
        'Args': d.ArgSetId('arg_set_id'),
      },
      wellKnownTypes,
    );
  }

  viewTab() {
    return m(
      DetailsShell,
      {
        title: this.getTitle(),
      },
      m(
        GridLayout,
        m(GridLayoutColumn, m(Section, {title: 'Details'}, this.data.render())),
      ),
    );
  }

  getTitle(): string {
    if (this.config.pid !== undefined) {
      return `Process ${this.config.pid}`;
    }
    return `Process upid:${this.config.upid}`;
  }

  isLoading(): boolean {
    return this.data.isLoading();
  }
}
