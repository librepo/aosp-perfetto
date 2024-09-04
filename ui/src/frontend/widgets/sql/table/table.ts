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
import {
  filterTitle,
  SqlColumn,
  sqlColumnId,
  TableColumn,
  tableColumnId,
  TableManager,
} from './column';
import {Button} from '../../../../widgets/button';
import {MenuDivider, MenuItem, PopupMenu2} from '../../../../widgets/menu';
import {buildSqlQuery} from './query_builder';
import {Icons} from '../../../../base/semantic_icons';
import {sqliteString} from '../../../../base/string_utils';
import {
  ColumnType,
  Row,
  SqlValue,
} from '../../../../trace_processor/query_result';
import {Anchor} from '../../../../widgets/anchor';
import {BasicTable} from '../../../../widgets/basic_table';
import {Spinner} from '../../../../widgets/spinner';

import {ArgumentSelector} from './argument_selector';
import {
  FILTER_OPTION_TO_OP,
  FilterOption,
  NULL_FILTER_OPTIONS,
  NUMERIC_FILTER_OPTIONS,
  STRING_FILTER_OPTIONS,
} from './render_cell_utils';
import {SqlTableState} from './state';
import {SqlTableDescription} from './table_description';
import {Intent} from '../../../../widgets/common';
import {addHistogramTab} from '../../../charts/histogram/tab';
import {Form} from '../../../../widgets/form';
import {TextInput} from '../../../../widgets/text_input';
import {Select} from '../../../../widgets/select';

export interface SqlTableConfig {
  readonly state: SqlTableState;
}

function renderCell(
  column: TableColumn,
  row: Row,
  state: SqlTableState,
): m.Children {
  const {columns} = state.getCurrentRequest();
  const sqlValue = row[columns[sqlColumnId(column.primaryColumn())]];

  const additionalValues: {[key: string]: SqlValue} = {};
  const dependentColumns =
    column.dependentColumns !== undefined ? column.dependentColumns() : {};
  for (const [key, col] of Object.entries(dependentColumns)) {
    additionalValues[key] = row[columns[sqlColumnId(col)]];
  }

  return column.renderCell(sqlValue, getTableManager(state), additionalValues);
}

function columnTitle(column: TableColumn): string {
  if (column.getTitle !== undefined) {
    const title = column.getTitle();
    if (title !== undefined) return title;
  }
  return sqlColumnId(column.primaryColumn());
}

interface AddColumnMenuItemAttrs {
  table: SqlTable;
  state: SqlTableState;
  index: number;
}

// This is separated into a separate class to store the index of the column to be
// added and increment it when multiple columns are added from the same popup menu.
class AddColumnMenuItem implements m.ClassComponent<AddColumnMenuItemAttrs> {
  // Index where the new column should be inserted.
  // In the regular case, a click would close the popup (destroying this class) and
  // the `index` would not change during its lifetime.
  // However, for mod-click, we want to keep adding columns to the right of the recently
  // added column, so to achieve that we keep track of the index and increment it for
  // each new column added.
  index: number;

  constructor({attrs}: m.Vnode<AddColumnMenuItemAttrs>) {
    this.index = attrs.index;
  }

  view({attrs}: m.Vnode<AddColumnMenuItemAttrs>) {
    return m(
      MenuItem,
      {label: 'Add column', icon: Icons.AddColumn},
      attrs.table.renderAddColumnOptions((column) => {
        attrs.state.addColumn(column, this.index++);
      }),
    );
  }
}

interface FilterConfig {
  readonly filterOptions: Array<FilterOption>;
  readonly filterValueConverter?: (input: string) => ColumnType;
}

export class SqlTable implements m.ClassComponent<SqlTableConfig> {
  private readonly table: SqlTableDescription;

  private state: SqlTableState;

  constructor(vnode: m.Vnode<SqlTableConfig>) {
    this.state = vnode.attrs.state;
    this.table = this.state.config;
  }

  renderFilters(): m.Children {
    const filters: m.Child[] = [];
    for (const filter of this.state.getFilters()) {
      const label = filterTitle(filter);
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

  renderAddColumnOptions(addColumn: (column: TableColumn) => void): m.Children {
    // We do not want to add columns which already exist, so we track the
    // columns which we are already showing here.
    // TODO(altimin): Theoretically a single table can have two different
    // arg_set_ids, so we should track (arg_set_id_column, arg_name) pairs here.
    const existingColumnIds = new Set<string>();

    for (const column of this.state.getSelectedColumns()) {
      existingColumnIds.add(tableColumnId(column));
    }

    const result = [];
    for (const column of this.table.columns) {
      if (column instanceof TableColumn) {
        if (existingColumnIds.has(tableColumnId(column))) continue;
        result.push(
          m(MenuItem, {
            label: columnTitle(column),
            onclick: () => addColumn(column),
          }),
        );
      } else {
        result.push(
          m(
            MenuItem,
            {
              label: column.getTitle(),
            },
            m(ArgumentSelector, {
              alreadySelectedColumnIds: existingColumnIds,
              tableManager: getTableManager(this.state),
              columnSet: column,
              onArgumentSelected: (column: TableColumn) => {
                addColumn(column);
              },
            }),
          ),
        );
        continue;
      }
    }
    return result;
  }

  renderColumnFilterOptions(
    c: TableColumn,
    value: string,
    state: SqlTableState,
    filterConfig: FilterConfig,
  ): m.Child {
    const {filterOptions, filterValueConverter} = filterConfig;
    let selectedFilterOp = FILTER_OPTION_TO_OP[filterOptions[0]];
    const isNonNullOp = (selectedOp: string) =>
      selectedOp.toLowerCase() !== FilterOption.IS_NULL &&
      selectedOp.toLocaleLowerCase() !== FilterOption.IS_NOT_NULL;

    const selectOptionItems = filterOptions.map((label) =>
      m(
        'option',
        {
          value: FILTER_OPTION_TO_OP[label],
          selected:
            selectedFilterOp === FILTER_OPTION_TO_OP[label] ? true : undefined,
        },
        label,
      ),
    );

    return m(
      Form,
      {
        onSubmit: () => {
          state.addFilter({
            op: (cols) =>
              isNonNullOp(selectedFilterOp) && filterValueConverter
                ? `${cols[0]} ${selectedFilterOp} ${filterValueConverter(value)}`
                : `${cols[0]} ${selectedFilterOp}`,
            columns:
              typeof c.dependentColumns !== 'undefined' &&
              typeof c.dependentColumns().name !== 'undefined'
                ? [c.dependentColumns().name]
                : [c.primaryColumn()],
          });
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
      // TODO (lydiatse@): Hide text field when is null or is not null is
      // the selected filter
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
    column: TableColumn,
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
        trigger: m(Anchor, {icon}, columnTitle(column)),
      },
      sorted !== 'DESC' &&
        m(MenuItem, {
          label: 'Sort: highest first',
          icon: Icons.SortedDesc,
          onclick: () => {
            this.state.sortBy({
              column: column.primaryColumn(),
              direction: 'DESC',
            });
          },
        }),
      sorted !== 'ASC' &&
        m(MenuItem, {
          label: 'Sort: lowest first',
          icon: Icons.SortedAsc,
          onclick: () => {
            this.state.sortBy({
              column: column.primaryColumn(),
              direction: 'ASC',
            });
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
      m(MenuItem, {
        label: 'Create histogram',
        icon: Icons.Chart,
        onclick: () => {
          const columnAlias =
            this.state.getCurrentRequest().columns[
              sqlColumnId(column.primaryColumn())
            ];
          addHistogramTab(
            {
              sqlColumn: columnAlias,
              columnTitle: columnTitle(column),
              filters: this.state.getFilters(),
              tableDisplay: this.table.displayName ?? this.table.name,
              query: this.state.getSqlQuery(
                Object.fromEntries([[columnAlias, column.primaryColumn()]]),
              ),
              aggregationType: column.aggregation?.().aggregationType,
            },
            this.state.engine,
          );
        },
      }),
      // Menu items before divider apply to selected column
      m(MenuDivider),
      // Menu items after divider apply to entire table
      m(AddColumnMenuItem, {table: this, state: this.state, index}),
    );
  }

  getFilterConfig(columnType: string | undefined): FilterConfig {
    let filterValueConverter: undefined | ((input: string) => ColumnType);
    let filterOptions: Array<FilterOption> = [];

    if (columnType) {
      switch (columnType) {
        case 'string':
          filterValueConverter = (input: string) => sqliteString(input);
          filterOptions.push(FilterOption.GLOB);
          filterOptions = filterOptions.concat(STRING_FILTER_OPTIONS);
          break;
        case 'bigint':
          filterValueConverter = (input: string) => BigInt(input);
          filterOptions = filterOptions.concat(NUMERIC_FILTER_OPTIONS);
          break;
        case 'number':
          filterValueConverter = (input: string) => Number(input);
          filterOptions = filterOptions.concat(NUMERIC_FILTER_OPTIONS);
          break;
        default:
          filterValueConverter = (input: string) => input;
      }
    }

    filterOptions = filterOptions.concat(NULL_FILTER_OPTIONS);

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
                  column.getTableViewDataType
                    ? column.getTableViewDataType().tableViewDataType
                    : undefined,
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

function getTableManager(state: SqlTableState): TableManager {
  return {
    addFilter: (filter) => {
      state.addFilter(filter);
    },
    engine: state.engine,
    getSqlQuery: (columns: {[key: string]: SqlColumn}) =>
      buildSqlQuery({
        table: state.config.name,
        columns,
        filters: state.getFilters(),
        orderBy: state.getOrderedBy(),
      }),
  };
}
