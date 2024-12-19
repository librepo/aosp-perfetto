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
import {
  SqlModule,
  SqlModules,
  SqlTable,
} from '../dev.perfetto.SqlModules/sql_modules';
import {
  MultiSelect,
  MultiSelectDiff,
  MultiSelectOption,
} from '../../widgets/multiselect';
import {Section} from '../../widgets/section';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {QueryBuilderJoin} from './query_builder_operations/join';

export interface QueryBuilderTable {
  tableName: string;
  asSqlTable: SqlTable;
  columnOptions: MultiSelectOption[];
  sql: string;
}

export interface QueryBuilderState {
  mainTable?: QueryBuilderTable;
}

export interface QueryBuilderAttrs extends PageWithTraceAttrs {
  readonly sqlModules: SqlModules;
  readonly state: QueryBuilderState;
}

export class QueryBuilder implements m.ClassComponent<QueryBuilderAttrs> {
  view({attrs}: m.CVnode<QueryBuilderAttrs>) {
    // Take care of all async dependencies.
    const trace = attrs.trace;
    const tables = attrs.sqlModules.listTables();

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
          const colOptions = getMultiChoiceColumnsForTable(
            tableName,
            attrs.sqlModules,
          );
          const module = attrs.sqlModules.getModuleForTable(tableName);
          if (module === undefined) {
            return;
          }
          const sqlTable = module.getTable(tableName);
          if (sqlTable === undefined) {
            return;
          }
          attrs.state.mainTable = {
            tableName: tableName,
            columnOptions: colOptions,
            asSqlTable: sqlTable,
            sql: getSql(
              tableName,
              colOptions,
              attrs.sqlModules.getModuleForTable(tableName),
            ),
          };
        },
      });
    }

    function renderPickColumns(): m.Child {
      if (attrs.state.mainTable === undefined) {
        return;
      }
      return m(MultiSelect, {
        options: attrs.state.mainTable.columnOptions,
        repeatCheckedItemsAtTop: false,
        fixedSize: false,

        onChange: (diffs: MultiSelectDiff[]) => {
          diffs.forEach(({id, checked}) => {
            if (attrs.state.mainTable === undefined) {
              return;
            }
            for (const option of attrs.state.mainTable.columnOptions) {
              if (option.id == id) {
                option.checked = checked;
              }
            }
          });

          if (attrs.state.mainTable === undefined) {
            return;
          }
          attrs.state.mainTable.sql = getSql(
            attrs.state.mainTable.tableName,
            attrs.state.mainTable.columnOptions,
            attrs.sqlModules.getModuleForTable(attrs.state.mainTable.tableName),
          );
        },
      });
    }

    function renderOperationButtons(): m.Child {
      return m(SegmentedButtons, {
        ...attrs,
        options: [{label: 'JOIN on ID'}, {label: 'INTERSECT'}],
        selectedOption: 0,
        onOptionSelected: () => {},
      });
    }

    return m(
      '.explore-page__columnar',
      renderChooseTable(),
      attrs.state.mainTable && [
        m('.explore-page__rowish', [
          m(
            Section,
            {title: `Table: ${attrs.state.mainTable.tableName}`},
            renderPickColumns(),
          ),
          m('.explore-page__columnar', [
            renderOperationButtons(),
            m(QueryBuilderJoin, {
              mainTable: attrs.state.mainTable,
              trace: attrs.trace,
            }),
          ]),
        ]),
      ],
    );
  }
}

function formatIncludeSql(include: string): string {
  return `INCLUDE PERFETTO MODULE ${include};`;
}

function selectFromTable(tableName: string, selectedCols: string[]): string {
  const cols = selectedCols.join(',\n  ');
  return `SELECT\n  ${cols}\nFROM ${tableName};`;
}

function getSql(
  tableName: string,
  columnOptions: MultiSelectOption[],
  module: SqlModule | undefined,
): string {
  const checkedCols = columnOptions
    .filter((opt) => opt.checked)
    .map((opt) => opt.name);

  if (checkedCols.length === 0) {
    return 'NO COLUMNS SELECTED';
  }

  if (module === undefined) {
    return 'NO MODULE FOUND';
  }

  return (
    formatIncludeSql(module.includeKey) +
    '\n' +
    selectFromTable(tableName, checkedCols)
  );
}

function getMultiChoiceColumnsForTable(
  tableName: string,
  sqlModules: SqlModules,
): MultiSelectOption[] {
  const module = sqlModules.getModuleForTable(tableName);
  if (module === undefined) {
    return [];
  }
  const cols = module.getTable(tableName)?.columns;
  if (cols === undefined) {
    return [];
  }
  return cols.map((c) => ({id: c.name, name: c.name, checked: true}));
}
