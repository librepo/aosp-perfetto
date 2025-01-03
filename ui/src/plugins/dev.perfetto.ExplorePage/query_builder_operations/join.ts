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
import {QueryBuilderTable} from '../query_builder';
import {TextParagraph} from '../../../widgets/text_paragraph';
import {
  SqlColumn,
  SqlModules,
  SqlTable,
} from '../../dev.perfetto.SqlModules/sql_modules';
import {Select} from '../../../widgets/select';
import {assertExists} from '../../../base/logging';
import {Checkbox} from '../../../widgets/checkbox';

export interface JoinOperationAttrs {
  readonly mainTable: QueryBuilderTable;
  readonly sqlModules: SqlModules;
}

export class QueryBuilderJoin implements m.ClassComponent<JoinOperationAttrs> {
  private joinCol?: SqlColumn;
  private joinTable?: SqlTable;

  view({attrs}: m.CVnode<JoinOperationAttrs>) {
    const selectJoinColumn = (): m.Child => {
      return m(
        Select,
        {
          id: 'join_id_col_chosen',
          onchange: (e: Event) => {
            const colName = (e.target as HTMLSelectElement).value;
            for (const c of attrs.mainTable.asSqlTable.columns) {
              if (c.name === colName) {
                this.joinCol = c;
                return;
              }
            }
          },
          value: this.joinCol?.name,
        },
        getJoinIdColumns(attrs.mainTable).map((c) => m('option', c.name)),
      );
    };

    const joinIdColsStr = getJoinIdColumns(attrs.mainTable)
      .map((c) => `${c.name} (${c.type.name})`)
      .join(', ');

    return m(
      '.explore-page__columnar',
      m(TextParagraph, {text: `JoinId columns: ${joinIdColsStr}`}),
      selectJoinColumn(),
      this.joinCol &&
        m(TablePicker, {
          joinCol: this.joinCol,
          sqlModules: attrs.sqlModules,
          onTablePicked: (arg) => {
            this.joinTable = arg;
          },
        }),
      this.joinTable &&
        m(TextParagraph, {
          text: `Join with table '${this.joinTable.name}' on '${attrs.mainTable.tableName}.${this.joinCol?.name}'`,
        }),
    );
  }
}

interface TablePickerAttrs {
  readonly joinCol: SqlColumn;
  readonly sqlModules: SqlModules;
  readonly onTablePicked: (table: SqlTable) => void;
}

class TablePicker implements m.ClassComponent<TablePickerAttrs> {
  private trivialOrLinkedTable?: 'trivial' | 'linked';
  private linkedIdTables: SqlTable[] = [];

  private pickedTable?: SqlTable;

  view({attrs}: m.CVnode<TablePickerAttrs>) {
    this.linkedIdTables = attrs.sqlModules.findAllTablesWithLinkedId(
      assertExists(attrs.joinCol.type.tableAndColumn),
    );
    const joinCol = attrs.joinCol;

    const selectForLinkedId = (): m.Child => {
      return m(
        Select,
        {
          id: 'join_id_col_chosen',
          onchange: (e: Event) => {
            const tableName = (e.target as HTMLSelectElement).value;
            for (const t of this.linkedIdTables) {
              if (t.name === tableName) {
                this.pickedTable = t;
                attrs.onTablePicked(t);
              }
            }
          },
          value: this.pickedTable?.name,
        },
        this.linkedIdTables.map((t) => m('option', t.name)),
      );
    };

    return m(
      '',
      m(
        '',
        joinCol.type.tableAndColumn &&
          m(Checkbox, {
            checked: this.trivialOrLinkedTable === 'trivial',
            label: `Trivial join on '${joinCol.type.tableAndColumn.table}'`,
            onchange: () => {
              if (joinCol.type.tableAndColumn === undefined) {
                return;
              }
              this.trivialOrLinkedTable = 'trivial';
              const t = attrs.sqlModules.getTable(
                joinCol.type.tableAndColumn.table,
              );
              this.pickedTable = t;
              if (t !== undefined) {
                attrs.onTablePicked(t);
              }
            },
          }),
      ),
      this.linkedIdTables.length !== 0 &&
        m(
          '',
          m(Checkbox, {
            checked: this.trivialOrLinkedTable === 'linked',
            label: `Linked join`,
            onchange: () => {
              this.trivialOrLinkedTable = 'linked';
            },
          }),
          this.trivialOrLinkedTable === 'linked' && selectForLinkedId(),
        ),
    );
  }
}

function getJoinIdColumns(t: QueryBuilderTable): SqlColumn[] {
  const allMatchedColumns: string[] = getAllMatchedColumns(t);
  return t.asSqlTable
    .getJoinIdColumns()
    .filter((c) => allMatchedColumns.includes(c.name));
}

function getAllMatchedColumns(t: QueryBuilderTable): string[] {
  return t.columnOptions.filter((c) => c.checked).map((c) => c.name);
}
