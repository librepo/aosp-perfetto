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

import {isString} from '../../../../base/object_utils';
import {Icons} from '../../../../base/semantic_icons';
import {sqliteString} from '../../../../base/string_utils';
import {Engine} from '../../../../trace_processor/engine';
import {ColumnType, Row} from '../../../../trace_processor/query_result';
import {Anchor} from '../../../../widgets/anchor';
import {BasicTable} from '../../../../widgets/basic_table';
import {Button} from '../../../../widgets/button';
import {MenuDivider, MenuItem, PopupMenu2} from '../../../../widgets/menu';
import {Spinner} from '../../../../widgets/spinner';

import {ArgumentSelector} from './argument_selector';
import {argColumn, Column, columnFromSqlTableColumn} from './column';
import {
  FILTER_OPTION_TO_OP,
  FilterOptions,
  NUMERIC_FILTER_OPTIONS,
  renderCell,
  STRING_FILTER_OPTIONS,
} from './render_cell';
import {SqlTableState} from './state';
import {isArgSetIdColumn, SqlTableDescription} from './table_description';
import {Intent} from '../../../../widgets/common';
import {addHistogramTab} from '../../../charts/histogram/tab';
import {Form} from '../../../../widgets/form';
import {TextInput} from '../../../../widgets/text_input';
import {Select} from '../../../../widgets/select';

export interface SqlTableConfig {
  readonly state: SqlTableState;
}

interface FilterConfig {
  readonly filterValueConverter: (input: string) => ColumnType;
  readonly filterOptions: Array<FilterOptions>;
}

export class SqlTable implements m.ClassComponent<SqlTableConfig> {
  private readonly table: SqlTableDescription;
  private readonly engine: Engine;

  private state: SqlTableState;

  constructor(vnode: m.Vnode<SqlTableConfig>) {
    this.state = vnode.attrs.state;
    this.table = this.state.table;
    this.engine = this.state.engine;
  }

  renderFilters(): m.Children {
    const filters: m.Child[] = [];
    for (const filter of this.state.getFilters()) {
      const label = isString(filter)
        ? filter
        : `Arg(${filter.argName}) ${filter.op}`;
      filters.push(
        m(Button, {
          label,
          icon: 'close',
          intent: Intent.Primary,
          onclick: () => {
            this.state.removeFilter(filter);
          },
        }),
      );
    }
    return filters;
  }

  renderAddColumnOptions(addColumn: (column: Column) => void): m.Children {
    // We do not want to add columns which already exist, so we track the
    // columns which we are already showing here.
    // TODO(altimin): Theoretically a single table can have two different
    // arg_set_ids, so we should track (arg_set_id_column, arg_name) pairs here.
    const existingColumns = new Set<string>();

    for (const column of this.state.getSelectedColumns()) {
      existingColumns.add(column.alias);
    }

    const result = [];
    for (const column of this.table.columns) {
      if (existingColumns.has(column.name)) continue;
      if (isArgSetIdColumn(column)) {
        result.push(
          m(
            MenuItem,
            {
              label: column.name,
            },
            m(ArgumentSelector, {
              engine: this.engine,
              argSetId: column,
              tableName: this.table.name,
              constraints: this.state.getQueryConstraints(),
              alreadySelectedColumns: existingColumns,
              onArgumentSelected: (argument: string) => {
                addColumn(argColumn(this.table.name, column, argument));
              },
            }),
          ),
        );
        continue;
      }
      result.push(
        m(MenuItem, {
          label: column.name,
          onclick: () => addColumn(columnFromSqlTableColumn(column)),
        }),
      );
    }
    return result;
  }

  renderColumnFilterOptions(
    c: Column,
    value: string,
    state: SqlTableState,
    filterConfig: FilterConfig,
  ): m.Child {
    let selectedFilterOp = FILTER_OPTION_TO_OP.get(FilterOptions.GLOB);
    const selectOptionItems = filterConfig.filterOptions.map((label) =>
      m(
        'option',
        {
          value: FILTER_OPTION_TO_OP.get(label),
          selected:
            selectedFilterOp === FILTER_OPTION_TO_OP.get(label)
              ? true
              : undefined,
        },
        label,
      ),
    );

    return m(
      Form,
      {
        onSubmit: () => {
          state.addFilter(
            `${c.expression} ${selectedFilterOp} ${filterConfig.filterValueConverter(value)}`,
          );
        },
        submitLabel: 'Filter',
      },
      m(
        Select,
        {
          id: 'column_filter',
          oninput: (e: Event) => {
            if (!e.target) return;
            selectedFilterOp = (e.target as HTMLSelectElement).value;
          },
        },
        selectOptionItems,
      ),
      m(TextInput, {
        id: 'column_filter_value',
        ref: 'COLUMN_FILTER_VALUE',
        onkeydown: (e: KeyboardEvent) => {
          // Allow Esc to close popup.
          if (e.key === 'Escape') return;
        },
        oninput: (e: KeyboardEvent) => {
          if (!e.target) return;
          value = (e.target as HTMLInputElement).value;
        },
      }),
    );
  }

  renderColumnHeader(
    column: Column,
    index: number,
    filterConfig: FilterConfig,
  ) {
    const sorted = this.state.isSortedBy(column);
    const icon =
      sorted === 'ASC'
        ? Icons.SortedAsc
        : sorted === 'DESC'
          ? Icons.SortedDesc
          : Icons.ContextMenu;

    const filterValue = '';
    return m(
      PopupMenu2,
      {
        trigger: m(Anchor, {icon}, column.title),
      },
      m(
        MenuItem,
        {label: 'Add filter', icon: Icons.Filter},
        this.renderColumnFilterOptions(
          column,
          filterValue,
          this.state,
          filterConfig,
        ),
      ),
      sorted !== 'DESC' &&
        m(MenuItem, {
          label: 'Sort: highest first',
          icon: Icons.SortedDesc,
          onclick: () => {
            this.state.sortBy({column, direction: 'DESC'});
          },
        }),
      sorted !== 'ASC' &&
        m(MenuItem, {
          label: 'Sort: lowest first',
          icon: Icons.SortedAsc,
          onclick: () => {
            this.state.sortBy({column, direction: 'ASC'});
          },
        }),
      sorted !== undefined &&
        m(MenuItem, {
          label: 'Unsort',
          icon: Icons.Close,
          onclick: () => this.state.unsort(),
        }),
      this.state.getSelectedColumns().length > 1 &&
        m(MenuItem, {
          label: 'Hide',
          icon: Icons.Hide,
          onclick: () => this.state.hideColumnAtIndex(index),
        }),
      m(MenuItem, {
        label: 'Create histogram',
        icon: Icons.Chart,
        onclick: () => {
          addHistogramTab(
            {
              sqlColumn: column.alias,
              columnTitle: column.title,
              filters: this.state.getFilters(),
              tableDisplay: this.table.displayName,
              query: this.state.buildSqlSelectStatement().selectStatement,
            },
            this.engine,
          );
        },
      }),
      // Menu items before divider apply to selected column
      m(MenuDivider),
      // Menu items after divider apply to entire table
      m(
        MenuItem,
        {label: 'Add column', icon: Icons.AddColumn},
        this.renderAddColumnOptions((column) => {
          this.state.addColumn(column, index);
        }),
      ),
    );
  }

  getFilterConfig(columnType: ColumnType): FilterConfig {
    let filterValueConverter: (input: string) => ColumnType;
    let filterOptions: Array<FilterOptions> = [FilterOptions.GLOB].concat(
      NUMERIC_FILTER_OPTIONS,
    );

    switch (columnType) {
      case 'string':
        filterValueConverter = (input: string) => sqliteString(input);
        filterOptions = [FilterOptions.GLOB].concat(STRING_FILTER_OPTIONS);
        break;
      case 'bigint':
        filterValueConverter = (input: string) => BigInt(input);
        break;
      case 'number':
        filterValueConverter = (input: string) => Number(input);
        break;
      default:
        filterValueConverter = (input: string) => input;
    }
    return {filterValueConverter, filterOptions};
  }

  view() {
    const rows = this.state.getDisplayedRows();

    return [
      m('div', this.renderFilters()),
      m(
        BasicTable<Row>,
        {
          data: rows,
          columns: this.state.getSelectedColumns().map((column, i) => {
            return {
              title: this.renderColumnHeader(
                column,
                i,
                this.getFilterConfig(
                  rows.length > 0 ? typeof rows[0][column.alias] : 'string',
                ),
              ),
              render: (row: Row) => renderCell(column, row, this.state),
            };
          }),
        },
        this.state.isLoading() && m(Spinner),
        this.state.getQueryError() !== undefined &&
          m('.query-error', this.state.getQueryError()),
      ),
    ];
  }
}

export {SqlTableDescription};
