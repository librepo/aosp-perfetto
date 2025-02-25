// Copyright (C) 2025 The Android Open Source Project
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

// This file contains the definitions of:
// - Perfetto SQL (https://perfetto.dev/docs/analysis/perfetto-sql-syntax) concepts,
//   including tables, views, columns, types, functions, and macros.
// - stdlib (https://perfetto.dev/docs/analysis/stdlib-docs) concepts, including
//   packages and modules.

// The definition of a Perfetto SQL table/view.
// See https://perfetto.dev/docs/analysis/perfetto-sql-syntax#creating-efficient-tables.
export interface TableOrView {
  readonly type: 'table' | 'view';
  // Unique sqlite identifier for this table / view.
  readonly name: string;
  // Name of the Perfetto SQL module that this table belongs to.
  readonly includeKey?: string;
  // User-provided comment for this table / view.
  readonly description: string;
  // Columns in this table / view.
  readonly columns: PerfettoSqlColumn[];

  // ID column for this table, if it exists.
  readonly idColumn?: PerfettoSqlColumn;
}

// PerfettoSQL type.
// See http://perfetto.dev/docs/analysis/perfetto-sql-syntax#type-system.
export type PerfettoSqlType = {
  kind: 'long' | 'double' | 'string' | 'bytes' | 'timestamp' | 'duration' | 'argsetid';
} | {
  kind: 'id';
  target?: TableAndColumn;
} | {
  kind: 'joinid';
  target: TableAndColumn;
};

// The definition of an argument of a Perfetto SQL function.
export interface SqlArgument {
  readonly name: string;
  readonly description: string;
  readonly type: PerfettoSqlType;
}

// The definition of a scalar Perfetto SQL function.
export interface SqlFunction {
  readonly name: string;
  readonly description: string;
  readonly args: SqlArgument[];
  readonly returnType: PerfettoSqlType;
  readonly returnDesc: string;
}

// The definition of Perfetto SQL table function.
export interface SqlTableFunction {
  readonly name: string;
  readonly description: string;
  readonly args: SqlArgument[];
  readonly returns: PerfettoSqlColumn[];
}

// See https://perfetto.dev/docs/analysis/perfetto-sql-syntax#defining-macros.
export type SqlMacroArgumentType = 'expr' | 'table_or_subquery' | 'column_name';

// The definition of an argument of a Perfetto SQL macro.
export interface SqlMacroArgument {
  readonly name: string;
  readonly description: string;
  readonly type: SqlMacroArgumentType;
}

// The definition of Perfetto SQL macro.
// https://perfetto.dev/docs/analysis/perfetto-sql-syntax#defining-macros
export interface PerfettoSqlMacro {
  readonly name: string;
  readonly description: string;
  readonly args: SqlMacroArgument[];
  readonly returnType: SqlMacroArgumentType;
}

// The definition of a column in Perfetto SQL table / view or a return of a table function.
export interface PerfettoSqlColumn {
  readonly name: string;
  readonly description: string;
  readonly type: PerfettoSqlType;
}

// A globally-unique identifier to a given column in a given table.
export interface TableAndColumn {
  table: string;
  column: string;
}

export function tableAndColumnEquals(a: TableAndColumn, b: TableAndColumn): boolean {
  return a.table === b.table && a.column === b.column;
}

// Handles the access to all of the Perfetto SQL modules accessible to Trace Processor.
export class Stdlib {
  private tables: Map<string, TableOrView> = new Map();

  constructor(public readonly modules: SqlPackage[]) {
    for (const table of this.listTables()) {
      this.tables.set(table.name, table);
    }
  }

  // Returns all tables/views between all loaded Perfetto SQL modules.
  listTables(): TableOrView[] {
    return this.modules.flatMap((m) => m.listTables());
  }

  // Returns Perfetto SQL table/view if it was loaded in one of the Perfetto
  // SQL module.
  getTable(tableName: string): TableOrView | undefined {
    return this.tables.get(tableName);
  }
}

// Handles the access to a specific Perfetto SQL Package. Package consists of
// Perfetto SQL modules.
export class SqlPackage {
  constructor(public readonly name: string, public readonly modules: SqlModule[]) {}

  // Returns all tables/views in this package.
  listTables(): TableOrView[] {
    return this.modules.flatMap((m) => m.tablesAndViews);
  }
}

// Handles the access to a specific Perfetto SQL module.
export interface SqlModule {
  readonly includeKey: string;
  readonly tablesAndViews: TableOrView[];
  readonly functions: SqlFunction[];
  readonly tableFunctions: SqlTableFunction[];
  readonly macros: PerfettoSqlMacro[];
}
