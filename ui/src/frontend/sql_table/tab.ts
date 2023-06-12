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

import {AddDebugTrackMenu} from '../../tracks/debug/add_debug_track_menu';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from '../bottom_tab';
import {copyToClipboard} from '../clipboard';
import {globals} from '../globals';
import {Icons} from '../semantic_icons';
import {Button} from '../widgets/button';
import {DetailsShell} from '../widgets/details_shell';
import {MenuItem, PopupMenu2} from '../widgets/menu';
import {Popup, PopupPosition} from '../widgets/popup';
import {TextInput} from '../widgets/text_input';
import {exists} from '../widgets/utils';

import {SqlTableState} from './state';
import {DisplayOptions, SqlTable} from './table';
import {SqlTableDescription, tableDisplayName} from './table_description';

interface ExtraArgColumn {
  type: 'arg', argSetIdColumn: string, argName: string,
}

type ExtraColumn = ExtraArgColumn;

interface SqlTableTabConfig {
  table: SqlTableDescription;
  displayName?: string;
  filters?: string[];
  // Additional imports to be added to the query (e.g. for the filters).
  imports?: string[];
  // Extra columns to be shown by default.
  extraColumns?: ExtraColumn[];
}

interface AddExpressionColumnMenuAttrs {
  state: SqlTableState;
}

// Unique ID for expression columns.
let expressionId = 1;

class AddExpressionColumnMenu implements
    m.ClassComponent<AddExpressionColumnMenuAttrs> {
  title?: string;
  expression: string = '';

  view({attrs}: m.CVnode<AddExpressionColumnMenuAttrs>) {
    return [
      m(TextInput, {
        oninput: (event: Event) => {
          const eventTarget = event.target as HTMLTextAreaElement;
          this.title = eventTarget.value;
          globals.rafScheduler.scheduleFullRedraw();
        },
        value: this.title,
        placeholder: 'Column name',
      }),
      m(TextInput, {
        oninput: (event: Event) => {
          const eventTarget = event.target as HTMLTextAreaElement;
          this.expression = eventTarget.value;
          globals.rafScheduler.scheduleFullRedraw();
        },
        value: this.expression,
        placeholder: 'SQL expression',
      }),
      m(Button, {
        label: 'Add column',
        onclick: () => {
          attrs.state.addColumn({
            type: 'expression',
            id: ++expressionId,
            title: this.title,
            expression: this.expression,
          });
        }
      }),
    ]
  }
}

export class SqlTableTab extends BottomTab<SqlTableTabConfig> {
  static readonly kind = 'org.perfetto.SqlTableTab';

  private state: SqlTableState;
  private displayOptions: DisplayOptions = {};

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.state = new SqlTableState(
        this.engine,
        this.config.table,
        this.config.filters,
        this.config.imports);
  }

  static create(args: NewBottomTabArgs): SqlTableTab {
    return new SqlTableTab(args);
  }

  viewTab() {
    const range = this.state.getDisplayedRange();
    const rowCount = this.state.getTotalRowCount();
    const navigation = m(
        'span',
        exists(range) && exists(rowCount) &&
            `Showing rows ${range.from}-${range.to} of ${rowCount}`,
        m(Button, {
          icon: Icons.GoBack,
          active: this.state.canGoBack(),
          onclick: () => this.state.goBack(),
        }),
        m(Button, {
          icon: Icons.GoForward,
          active: this.state.canGoForward(),
          onclick: () => this.state.goForward(),
        }),
    );
    const {selectStatement, columns} = this.state.buildSqlSelectStatement();
    const addDebugTrack =
        m(Popup,
          {
            trigger: m(Button, {label: 'Show debug track'}),
            position: PopupPosition.Top,
          },
          m(AddDebugTrackMenu, {
            dataSource: {
              sqlSource: selectStatement,
              columns: columns,
            },
            engine: this.engine,
          }));

    const advancedMenu = m(
        PopupMenu2,
        {
          trigger: m(Button, {label: 'Advanced'}),
        },
        this.displayOptions?.columnName !== 'underlying_sql_expression' &&
            m(MenuItem, {
              label: 'Show column expressions',
              onclick: () => {
                this.displayOptions.columnName = 'underlying_sql_expression';
                globals.rafScheduler.scheduleFullRedraw();
              }
            }),
        this.displayOptions?.columnName === 'underlying_sql_expression' &&
            m(MenuItem, {
              label: 'Show column names',
              onclick: () => {
                this.displayOptions.columnName = 'readable_name';
                globals.rafScheduler.scheduleFullRedraw();
              }
            }),
        m(MenuItem,
          {
            label: 'Add column from expression',
          },
          m(AddExpressionColumnMenu, {state: this.state})),
    );

    return m(
        DetailsShell,
        {
          title: 'Table',
          description:
              this.config.displayName ?? tableDisplayName(this.config.table),
          buttons: [
            navigation,
            addDebugTrack,
            m(Button, {
              label: 'Copy SQL query',
              onclick: () =>
                  copyToClipboard(this.state.getNonPaginatedSQLQuery()),
            }),
            advancedMenu,
            m(Button, {
              label: 'Close',
              onclick: () => this.close(),
            }),
          ],
        },
        m(SqlTable, {
          state: this.state,
          displayOptions: this.displayOptions,
        }));
  }

  renderTabCanvas() {}

  getTitle(): string {
    const rowCount = this.state.getTotalRowCount();
    const rows = rowCount === undefined ? '' : `(${rowCount})`;
    return `Table ${
        this.config.displayName ??
        tableDisplayName(this.config.table)} ${rows}`;
  }

  isLoading(): boolean {
    return this.state.isLoading();
  }
}

bottomTabRegistry.register(SqlTableTab);