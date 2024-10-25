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
import {PageWithTraceAttrs} from './pages';
import {Trace} from '../public/trace';
import {
  DurationColumn,
  StandardColumn,
  TimestampColumn,
} from './widgets/sql/table/well_known_columns';
import {SqlTableState} from './widgets/sql/table/state';
import {SqlTable} from './widgets/sql/table/table';
import {exists} from '../base/utils';
import {Menu, MenuItem, MenuItemAttrs} from '../widgets/menu';
import {TableColumn} from './widgets/sql/table/column';
import {raf} from '../core/raf_scheduler';
import {Button} from '../widgets/button';
import {Icons} from '../base/semantic_icons';
import {DetailsShell} from '../widgets/details_shell';

interface ExplorePageState {
  sqlTableState?: SqlTableState;
  selectedStdlibTable?: StdlibTable;
}

interface StdlibTable {
  name: string;
  module: string;
  columns: TableColumn[];
}

export class ExplorePage implements m.ClassComponent<PageWithTraceAttrs> {
  private readonly state: ExplorePageState;

  constructor() {
    this.state = {
      sqlTableState: undefined,
      selectedStdlibTable: undefined,
    };
  }

  // Show menu with standard library tables
  renderStdLibTableMenuItems(trace: Trace): m.Vnode<MenuItemAttrs, unknown>[] {
    // TODO (lydiatse@): The following is purely for prototyping and
    // should be derived from the actual stdlib itself rather than
    // being hardcoded.
    const stdlibTables: StdlibTable[] = [
      {
        name: 'android_binder_server_breakdown',
        module: 'android.binder_breakdown',
        columns: [
          new StandardColumn('binder_txn_id'),
          new StandardColumn('binder_reply_id'),
          new TimestampColumn('ts'),
          new DurationColumn('dur'),
          new StandardColumn('reason'),
        ],
      },
    ];

    return stdlibTables.map((table) => {
      return m(MenuItem, {
        label: table.name,
        onclick: () => {
          if (
            this.state.selectedStdlibTable &&
            table.name === this.state.selectedStdlibTable.name
          ) {
            return;
          }

          this.state.selectedStdlibTable = table;

          const sqlTableState = new SqlTableState(
            trace,
            {
              name: table.name,
              columns: table.columns,
            },
            {imports: [table.module]},
          );
          this.state.sqlTableState = sqlTableState;

          raf.scheduleDelayedFullRedraw();
        },
      });
    });
  }

  renderSqlTable() {
    if (this.state.sqlTableState === undefined) return;

    const range = this.state.sqlTableState.getDisplayedRange();
    const rowCount = this.state.sqlTableState.getTotalRowCount();

    const navigation = [
      exists(range) &&
        exists(rowCount) &&
        `Showing rows ${range.from}-${range.to} of ${rowCount}`,
      m(Button, {
        icon: Icons.GoBack,
        disabled: !this.state.sqlTableState.canGoBack(),
        onclick: () => this.state.sqlTableState!.goBack(),
      }),
      m(Button, {
        icon: Icons.GoForward,
        disabled: !this.state.sqlTableState.canGoForward(),
        onclick: () => this.state.sqlTableState!.goForward(),
      }),
    ];

    return m(
      DetailsShell,
      {
        title: 'Explore Table',
        buttons: [...navigation],
      },
      m(SqlTable, {
        state: this.state.sqlTableState,
      }),
    );
  }

  view({attrs}: m.CVnode<PageWithTraceAttrs>) {
    return m(
      '.explore-page',
      m(Menu, this.renderStdLibTableMenuItems(attrs.trace)),
      this.state.selectedStdlibTable !== undefined
        ? this.renderSqlTable()
        : null,
    );
  }
}
