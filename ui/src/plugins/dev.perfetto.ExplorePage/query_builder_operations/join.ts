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
import {QueryState} from '../explore_page_v2';
import {Button} from '../../../widgets/button';

export interface JoinOperationAttrs {
  readonly sqlModules: SqlModules;
  readonly queryState?: QueryState;
}

export interface JoinState {
  primaryJoinColumn?: SqlColumn;

  secondaryTable?: SqlTable;
  secondaryJoinColumn?: SqlColumn;

  primaryColumnsPicked?: ColumnControllerRows[];
  secondaryColumnsPicked?: ColumnControllerRows[];

  sql?: string;
}

export class QueryBuilderJoin implements m.ClassComponent<JoinOperationAttrs> {
  view({attrs}: m.CVnode<JoinOperationAttrs>) {
    if (
      attrs.queryState === undefined ||
      attrs.queryState.primaryTable === undefined
    ) {
      return;
    }
    const {primaryTable} = attrs.queryState;
    const selectJoinColumn = (): m.Child => {
      return m(
        Select,
        {
          id: 'choose_join_id_col',
          onchange: (e: Event) => {
            if (attrs.queryState?.primaryTable === undefined) {
              return;
            }
            const colName = (e.target as HTMLSelectElement).value;
            for (const c of attrs.queryState.primaryTable.asSqlTable.columns) {
              if (c.name === colName) {
                attrs.queryState.joinState = {primaryJoinColumn: c};
                return;
              }
            }
          },
          value: attrs.queryState?.joinState?.primaryJoinColumn?.name,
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
      if (attrs.queryState?.joinState?.secondaryTable === undefined) {
        return;
      }

      if (
        attrs.queryState.joinState.primaryColumnsPicked === undefined ||
        attrs.queryState.joinState.primaryColumnsPicked.length !==
          primaryTable.columnOptions.filter((c) => c.checked).length
      ) {
        attrs.queryState.joinState.primaryColumnsPicked = [];
        primaryTable.columnOptions
          .filter((c) => c.checked)
          .forEach((val) =>
            attrs.queryState?.joinState?.primaryColumnsPicked?.push(
              Object.assign({}, val),
            ),
          );
      }

      if (attrs.queryState.joinState.secondaryColumnsPicked === undefined) {
        attrs.queryState.joinState.secondaryColumnsPicked =
          attrs.queryState.joinState.secondaryTable.columns.map(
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
            options: attrs.queryState.joinState.primaryColumnsPicked,
            onChange: (diffs: ColumnControllerDiff[]) => {
              diffs.forEach(({id, checked}) => {
                if (
                  attrs.queryState?.joinState?.primaryColumnsPicked ===
                  undefined
                ) {
                  return;
                }
                for (const option of attrs.queryState.joinState
                  .primaryColumnsPicked) {
                  if (option.id == id) {
                    option.checked = checked;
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
            title: `From table: ${attrs.queryState.joinState.secondaryTable.name}`,
          },
          m(ColumnController, {
            options: attrs.queryState.joinState.secondaryColumnsPicked,
            onChange: (diffs: ColumnControllerDiff[]) => {
              diffs.forEach(({id, checked}) => {
                if (
                  attrs.queryState?.joinState?.secondaryColumnsPicked ===
                  undefined
                ) {
                  return;
                }
                for (const option of attrs.queryState.joinState
                  .secondaryColumnsPicked) {
                  if (option.id == id) {
                    option.checked = checked;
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
        attrs.queryState?.joinState?.primaryColumnsPicked === undefined ||
        attrs.queryState.joinState.secondaryColumnsPicked === undefined
      ) {
        return;
      }
      return findNameCollisions(
        attrs.queryState.joinState.primaryColumnsPicked,
        attrs.queryState.joinState.secondaryColumnsPicked,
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
      attrs.queryState?.joinState?.primaryJoinColumn &&
        m(SecondaryTableAndColumnSelector, {
          primaryJoinCol: attrs.queryState.joinState.primaryJoinColumn,
          sqlModules: attrs.sqlModules,
          onTablePicked: (arg) => {
            if (attrs.queryState?.joinState === undefined) {
              return;
            }
            attrs.queryState.joinState = {
              primaryJoinColumn: attrs.queryState.joinState.primaryJoinColumn,
              secondaryTable: arg,
            };
          },
          onColumnPicked: (arg) => {
            if (attrs.queryState?.joinState === undefined) {
              return;
            }
            attrs.queryState.joinState = {
              primaryJoinColumn: attrs.queryState.joinState.primaryJoinColumn,
              secondaryTable: attrs.queryState.joinState.secondaryTable,
              secondaryJoinColumn: arg,
            };
          },
        }),
      attrs.queryState?.joinState?.secondaryJoinColumn &&
        m(TextParagraph, {
          text: `JOIN USING '${attrs.queryState?.primaryTable?.name}\
          .${attrs.queryState?.joinState.primaryJoinColumn?.name}\
          = ${attrs.queryState?.joinState.secondaryTable?.name}\
          .${attrs.queryState?.joinState.secondaryJoinColumn.name}'`,
        }),
      pickColumnsForJoin(),
      renderCollisions(),
      attrs.queryState?.joinState?.secondaryJoinColumn &&
        m(Button, {
          label: 'Run JOIN',
          onclick: () => {
            if (
              attrs.queryState?.joinState === undefined ||
              findCollisions() === undefined ||
              findCollisions()?.length !== 0
            ) {
              return;
            }
            attrs.queryState.joinState.sql = getSql(attrs.queryState);
          },
        }),
      attrs.queryState?.joinState?.sql &&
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
  return t.columnOptions.filter((c) => c.checked).map((c) => c.name);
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
  return rows.filter((col) => col.checked).map((col) => col.name);
}

function findNameCollisions(
  primaryCols: ColumnControllerRows[],
  secondaryCols: ColumnControllerRows[],
): string[] {
  const primaryNames = new Set(getPickedColumnNames(primaryCols));
  return secondaryCols
    .filter((col) => col.checked && primaryNames.has(col.name))
    .map((c) => c.name);
}

function getSql(queryState: QueryState): string | undefined {
  if (
    queryState.primaryTable === undefined ||
    queryState.joinState === undefined
  ) {
    return;
  }
  const primary = queryState.primaryTable;
  const join = queryState.joinState;

  if (
    join.primaryColumnsPicked === undefined ||
    join.secondaryColumnsPicked === undefined
  ) {
    return;
  }

  const primaryCols = getPickedColumnNames(join.primaryColumnsPicked).map(
    (c) => `${primary.name}.${c}`,
  );
  const secondaryCols = getPickedColumnNames(join.secondaryColumnsPicked).map(
    (c) => `${join.secondaryTable?.name}.${c}`,
  );

  const allCols = primaryCols.concat(secondaryCols).join(',\n  ');

  return `SELECT
    ${allCols}
  FROM ${primary.name}
  JOIN ${join.secondaryTable?.name} ON ${primary.name}.${join.primaryJoinColumn?.name}=${join.secondaryTable?.name}.${join.secondaryJoinColumn?.name}`;
}
