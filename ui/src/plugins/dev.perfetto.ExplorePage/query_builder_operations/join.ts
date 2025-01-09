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
  TableAndColumn,
} from '../../dev.perfetto.SqlModules/sql_modules';
import {Select} from '../../../widgets/select';
import {Checkbox} from '../../../widgets/checkbox';
import {CheckboxAttrs} from '../../../widgets/checkbox';
import {
  ColumnController,
  ColumnControllerDiff,
  ColumnControllerRows,
} from '../column_controller';
import {Section} from '../../../widgets/section';
import {Button} from '../../../widgets/button';

export interface JoinOperationAttrs {
  readonly sqlModules: SqlModules;
  readonly table: QueryBuilderTable;
  joinState: JoinState;
}

export interface JoinState {
  primaryJoinColumn: SqlColumn | undefined;

  secondaryTable: SqlTable | undefined;
  secondaryJoinColumn: SqlColumn | undefined;

  primaryColumnsPicked: ColumnControllerRows[] | undefined;
  secondaryColumnsPicked: ColumnControllerRows[] | undefined;

  sql: string | undefined;
}

export function emptyJoinState(): JoinState {
  return {
    primaryJoinColumn: undefined,
    secondaryTable: undefined,
    secondaryJoinColumn: undefined,
    primaryColumnsPicked: undefined,
    secondaryColumnsPicked: undefined,
    sql: undefined,
  };
}

export class QueryBuilderJoin implements m.ClassComponent<JoinOperationAttrs> {
  view({attrs}: m.CVnode<JoinOperationAttrs>) {
    const primaryTable = attrs.table;
    const selectJoinColumn = (): m.Child => {
      return m(
        Select,
        {
          id: 'choose_join_id_col',
          onchange: (e: Event) => {
            const colName = (e.target as HTMLSelectElement).value;
            for (const c of attrs.table.asSqlTable.columns) {
              if (c.name === colName) {
                Object.assign(attrs.joinState, emptyJoinState());
                attrs.joinState.primaryJoinColumn = c;
                return;
              }
            }
          },
          value: attrs.joinState.primaryJoinColumn?.name,
        },
        getJoinIdColumns(primaryTable).map((c) => m('option', c.name)),
      );
    };

    const joinIdColsStr = getJoinIdColumns(primaryTable)
      .map(
        (c) =>
          `${c.name} (with '${c.type.tableAndColumn?.table}' on '${c.type.tableAndColumn?.column}')`,
      )
      .join(', ');

    const pickColumnsForJoin = (): m.Child => {
      if (attrs.joinState.secondaryTable === undefined) {
        return;
      }

      if (
        attrs.joinState.primaryColumnsPicked === undefined ||
        attrs.joinState.primaryColumnsPicked.length !==
          primaryTable.columnOptions.filter((c) => c.checked).length
      ) {
        attrs.joinState.primaryColumnsPicked = [];
        primaryTable.columnOptions
          .filter((c) => c.checked)
          .forEach((val) =>
            attrs.joinState.primaryColumnsPicked?.push(Object.assign({}, val)),
          );
        for (const c of attrs.joinState.primaryColumnsPicked) {
          if (c.alias) {
            c.name = c.alias;
            c.alias = undefined;
          }
        }
      }

      if (attrs.joinState.secondaryColumnsPicked === undefined) {
        attrs.joinState.secondaryColumnsPicked =
          attrs.joinState.secondaryTable.columns.map(
            (c) => new ColumnControllerRows(c),
          );
      }

      return m(
        '.explore-page__rowish',
        // Primary table columns
        m(
          Section,
          {title: `From table: ${primaryTable.name}`},
          m(ColumnController, {
            validColumns: true,
            options: attrs.joinState.primaryColumnsPicked,
            onChange: (diffs: ColumnControllerDiff[]) => {
              diffs.forEach(({id, checked, alias}) => {
                if (attrs.joinState.primaryColumnsPicked === undefined) {
                  return;
                }
                for (const option of attrs.joinState.primaryColumnsPicked) {
                  if (option.id == id) {
                    option.checked = checked;
                    option.alias = alias;
                  }
                }
              });
            },
          }),
        ),
        // Secondary table columns
        m(
          Section,
          {
            title: `From table: ${attrs.joinState.secondaryTable.name}`,
          },
          m(ColumnController, {
            options: attrs.joinState.secondaryColumnsPicked,
            validColumns: true,
            onChange: (diffs: ColumnControllerDiff[]) => {
              diffs.forEach(({id, checked, alias}) => {
                if (attrs.joinState.secondaryColumnsPicked === undefined) {
                  return;
                }
                for (const option of attrs.joinState.secondaryColumnsPicked) {
                  if (option.id == id) {
                    option.checked = checked;
                    option.alias = alias;
                  }
                }
              });
            },
          }),
        ),
      );
    };

    function findCollisions(): string[] | undefined {
      if (
        attrs.joinState.primaryColumnsPicked === undefined ||
        attrs.joinState.secondaryColumnsPicked === undefined
      ) {
        return;
      }
      return findNameCollisions(
        attrs.joinState.primaryColumnsPicked,
        attrs.joinState.secondaryColumnsPicked,
      );
    }

    function renderCollisions(): m.Child {
      const collisions = findCollisions();

      if (collisions === undefined || collisions.length === 0) {
        return;
      }

      return m(TextParagraph, {
        text: `Column names present in both tables: ${collisions.join(', ')}.\
         All names have to be unique.`,
      });
    }

    return m(
      '.explore-page__columnar',
      m(TextParagraph, {text: `JoinId columns: ${joinIdColsStr}`}),
      selectJoinColumn(),
      attrs.joinState.primaryJoinColumn &&
        m(SecondaryTableAndColumnSelector, {
          primaryJoinCol: attrs.joinState.primaryJoinColumn,
          sqlModules: attrs.sqlModules,
          onTablePicked: (arg) => {
            const newJoinState = emptyJoinState();
            newJoinState.primaryJoinColumn = attrs.joinState.primaryJoinColumn;
            newJoinState.secondaryTable = arg;
            Object.assign(attrs.joinState, newJoinState);
          },
          onColumnPicked: (arg) => {
            const newJoinState = emptyJoinState();
            newJoinState.primaryJoinColumn = attrs.joinState.primaryJoinColumn;
            newJoinState.secondaryTable = attrs.joinState.secondaryTable;
            newJoinState.secondaryJoinColumn = arg;
            Object.assign(attrs.joinState, newJoinState);
          },
        }),
      attrs.joinState.secondaryJoinColumn &&
        m(TextParagraph, {
          text: `JOIN USING '${attrs.table.name}\
          .${attrs.joinState.primaryJoinColumn?.name}\
          = ${attrs.joinState.secondaryTable?.name}\
          .${attrs.joinState.secondaryJoinColumn.name}'`,
        }),
      pickColumnsForJoin(),
      renderCollisions(),
      attrs.joinState?.secondaryJoinColumn &&
        m(Button, {
          label: 'Run JOIN',
          onclick: () => {
            if (
              findCollisions() === undefined ||
              findCollisions()?.length !== 0
            ) {
              return;
            }
            attrs.joinState.sql = getSql(attrs.table, attrs.joinState);
          },
        }),
      attrs.joinState?.sql &&
        m(TextParagraph, {
          text: `Finished running join.`,
          compressSpace: false,
        }),
    );
  }
}

interface SecondaryTableAndColumnPickerAttrs {
  readonly primaryJoinCol: SqlColumn;
  readonly sqlModules: SqlModules;

  readonly onTablePicked: (table: SqlTable) => void;
  readonly onColumnPicked: (column: SqlColumn) => void;
}

class SecondaryTableAndColumnSelector
  implements m.ClassComponent<SecondaryTableAndColumnPickerAttrs>
{
  private trivialOrLinkedTable?: 'trivial' | 'linked';
  private linkedIdTables: SqlTable[] = [];

  private selectedTable?: SqlTable;

  view({attrs}: m.CVnode<SecondaryTableAndColumnPickerAttrs>) {
    if (attrs.primaryJoinCol.type.tableAndColumn === undefined) {
      return;
    }

    this.linkedIdTables = attrs.sqlModules.findAllTablesWithLinkedId(
      attrs.primaryJoinCol.type.tableAndColumn,
    );

    const selectIfLinkedId = (): m.Child => {
      return m(
        Select,
        {
          id: 'join_id_col_chosen',
          onchange: (e: Event) => {
            const tableName = (e.target as HTMLSelectElement).value;
            for (const t of this.linkedIdTables) {
              if (t.name === tableName) {
                this.selectedTable = t;
                attrs.onTablePicked(t);
              }
            }
            if (this.selectedTable !== undefined) {
              const bla = getLinkedIdColumn(
                this.selectedTable,
                attrs.primaryJoinCol,
              );
              if (bla) {
                attrs.onColumnPicked(bla);
              }
            }
          },
          value: this.selectedTable?.name,
        },
        this.linkedIdTables.map((t) => m('option', t.name)),
      );
    };

    const trivialJoinCheckbox = (
      primaryTableAndColumn: TableAndColumn,
    ): CheckboxAttrs => {
      return {
        checked: this.trivialOrLinkedTable === 'trivial',
        label: `Trivial join on '${primaryTableAndColumn.table}'`,
        onchange: () => {
          if (primaryTableAndColumn === undefined) {
            return;
          }
          if (this.trivialOrLinkedTable === 'trivial') {
            this.trivialOrLinkedTable = undefined;
            this.selectedTable = undefined;
            return;
          }
          this.trivialOrLinkedTable = 'trivial';
          const t = attrs.sqlModules.getTable(primaryTableAndColumn.table);
          this.selectedTable = t;
          if (t !== undefined) {
            attrs.onTablePicked(t);
            for (const c of t.columns) {
              if (c.name === primaryTableAndColumn.column) {
                attrs.onColumnPicked(c);
              }
            }
          }
        },
      };
    };

    const joinCol = attrs.primaryJoinCol;
    return m(
      '',
      m(
        '',
        joinCol.type.tableAndColumn &&
          m(Checkbox, trivialJoinCheckbox(joinCol.type.tableAndColumn)),
      ),
      this.linkedIdTables.length !== 0 &&
        m(
          '',
          m(Checkbox, {
            checked: this.trivialOrLinkedTable === 'linked',
            label: `Linked join`,
            onchange: () => {
              if (this.trivialOrLinkedTable === 'linked') {
                this.trivialOrLinkedTable = undefined;
                this.selectedTable = undefined;
              } else {
                this.trivialOrLinkedTable = 'linked';
              }
            },
          }),
          this.trivialOrLinkedTable === 'linked' && selectIfLinkedId(),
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
  return t.columnOptions.filter((c) => c.checked).map((c) => c.column.name);
}

function getLinkedIdColumn(
  t: SqlTable,
  joinCol: SqlColumn,
): SqlColumn | undefined {
  if (joinCol.type.tableAndColumn === undefined) {
    return;
  }

  for (const c of t.columns) {
    if (
      c.type.shortName === 'id' &&
      c.type.tableAndColumn !== undefined &&
      c.type.tableAndColumn.isEqual(joinCol.type.tableAndColumn)
    ) {
      return c;
    }
  }
  return;
}

function getPickedColumnNames(rows: ColumnControllerRows[]): string[] {
  return rows.filter((col) => col.checked).map((col) => col.column.name);
}

function findNameCollisions(
  primaryCols: ColumnControllerRows[],
  secondaryCols: ColumnControllerRows[],
): string[] {
  const primaryNames = new Set(getPickedColumnNames(primaryCols));
  return secondaryCols
    .filter((col) => col.checked && primaryNames.has(col.column.name))
    .map((c) => c.column.name);
}

function getSql(
  table: QueryBuilderTable,
  joinState: JoinState,
): string | undefined {
  if (
    joinState.primaryColumnsPicked === undefined ||
    joinState.secondaryColumnsPicked === undefined
  ) {
    return;
  }

  const primaryCols = getPickedColumnNames(joinState.primaryColumnsPicked).map(
    (c) => `${table.name}.${c}`,
  );
  const secondaryCols = getPickedColumnNames(
    joinState.secondaryColumnsPicked,
  ).map((c) => `${joinState.secondaryTable?.name}.${c}`);

  const allCols = primaryCols.concat(secondaryCols).join(',\n  ');

  return `SELECT\n  ${allCols}\nFROM ${table.name}
  JOIN ${joinState.secondaryTable?.name} ON ${table.name}.${joinState.primaryJoinColumn?.name}=${joinState.secondaryTable?.name}.${joinState.secondaryJoinColumn?.name}`;
}
