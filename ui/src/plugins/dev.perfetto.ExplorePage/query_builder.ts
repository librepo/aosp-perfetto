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

import {PageWithTraceAttrs} from '../../public/page';
import {Button} from '../../widgets/button';
import {SqlModules, SqlTable} from '../dev.perfetto.SqlModules/sql_modules';
import {Section} from '../../widgets/section';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {
  QueryBuilderJoin,
  emptyJoinState,
} from './query_builder_operations/join';
import {
  ColumnController,
  ColumnControllerDiff,
  ColumnControllerRows,
} from './column_controller';
import {QueryState} from './explore_page';

export interface QueryBuilderTable {
  name: string;
  asSqlTable: SqlTable;
  columnOptions: ColumnControllerRows[];
  sql: string;
}

export interface QueryBuilderAttrs extends PageWithTraceAttrs {
  readonly sqlModules: SqlModules;
  readonly queryState: QueryState;
}

export class QueryBuilder implements m.ClassComponent<QueryBuilderAttrs> {
  view({attrs}: m.CVnode<QueryBuilderAttrs>) {
    // Take care of all async dependencies.
    const trace = attrs.trace;
    const tables = attrs.sqlModules.listTablesNames();

    function renderChooseTable(): m.Child {
      return m(Button, {
        label: 'Choose a table',
        onclick: async () => {
          const tableName = await trace.omnibox.prompt(
            'Choose a table...',
            tables,
          );
          if (tableName === undefined) {
            return;
          }
          const sqlTable = attrs.sqlModules.getTable(tableName);
          if (sqlTable === undefined) {
            return;
          }

          const colOptions = sqlTable.columns.map(
            (c) => new ColumnControllerRows(c),
          );

          attrs.queryState.primaryTable = {
            name: tableName,
            columnOptions: colOptions,
            asSqlTable: sqlTable,
            sql: getSql(tableName, colOptions, sqlTable.includeKey),
          };
        },
      });
    }

    function renderPickColumns(): m.Child {
      const primaryTable = attrs.queryState.primaryTable;
      if (primaryTable === undefined) {
        return;
      }
      return m(ColumnController, {
        options: primaryTable.columnOptions,
        validColumns: true,
        onChange: (diffs: ColumnControllerDiff[]) => {
          diffs.forEach(({id, checked, alias}) => {
            const primaryTable = attrs.queryState.primaryTable;
            if (primaryTable === undefined) {
              return;
            }
            for (const option of primaryTable.columnOptions) {
              if (option.id === id) {
                option.checked = checked;
                option.alias = alias;
              }
            }
          });

          if (attrs.queryState.primaryTable === undefined) {
            return;
          }

          attrs.queryState.primaryTable.sql = getSql(
            attrs.queryState.primaryTable.name,
            attrs.queryState.primaryTable.columnOptions,
            attrs.queryState.primaryTable.asSqlTable.includeKey,
          );
        },
      });
    }

    function renderOperationButtons(): m.Child {
      return m(SegmentedButtons, {
        ...attrs,
        options: [{label: 'JOIN on ID'}, {label: 'INTERSECT'}],
        selectedOption: 0,
        onOptionSelected: () => {
          attrs.queryState.joinState = emptyJoinState();
        },
      });
    }

    return m(
      '.explore-page__columnar',
      renderChooseTable(),
      attrs.queryState.primaryTable && [
        m('.explore-page__rowish', [
          m(
            Section,
            {title: `Table: ${attrs.queryState.primaryTable.name}`},
            renderPickColumns(),
          ),
          m('.explore-page__columnar', [
            renderOperationButtons(),
            attrs.queryState.joinState &&
              m(QueryBuilderJoin, {
                sqlModules: attrs.sqlModules,
                table: attrs.queryState.primaryTable,
                joinState: attrs.queryState.joinState,
              }),
          ]),
        ]),
      ],
    );
  }
}

function formatIncludeSql(include: string): string {
  return `INCLUDE PERFETTO MODULE ${include};\n`;
}

function selectFromTable(tableName: string, selectedCols: string[]): string {
  const cols = selectedCols.join(',\n  ');
  return `SELECT\n  ${cols}\nFROM ${tableName};`;
}

function getSql(
  tableName: string,
  columnOptions: ColumnControllerRows[],
  includeKey: string | undefined,
): string {
  const checkedCols = columnOptions
    .filter((opt) => opt.checked)
    .map((opt) =>
      opt.alias ? `${opt.column.name} as ${opt.alias}` : opt.column.name,
    );

  if (checkedCols.length === 0) {
    return 'NO COLUMNS SELECTED';
  }

  const include = includeKey === undefined ? '' : formatIncludeSql(includeKey);
  return `${include}\n${selectFromTable(tableName, checkedCols)}`;
}
