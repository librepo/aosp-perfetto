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

import {sqliteString} from '../../base/string_utils';
import {SqlTableColumn} from './table_description';

// This file contains the defintions of different column types that can be
// displayed in the table viewer.

// A column which corresponds to a given argument from the arg set defined
// by the value of the argSetId column.
interface ArgColumn {
  type: 'arg';
  argSetId: SqlTableColumn;
  argName: string;
}

// A column which corresponds to a SQL expression.
interface ExpressionColumn {
  type: 'expression';
  id: number;
  title?: string;
  expression: string;
}

// There are two concepts around columns: the columns of the underlying SQL
// table (represented by SqlTableColumn) and the columns that are actually
// displayed (represented by Column). They are related, but sometimes
// the mapping between them is not 1:1: e.g. the argument-related columns are
// backed by a single arg_set_id column.
export type Column = {
  type: 'table_column',
  column: SqlTableColumn,
}|ArgColumn|ExpressionColumn;

// Column title to be displayed in the table header.
export function columnTitle(column: Column): string {
  const title = (column: SqlTableColumn) => column.displayName ?? column.name;
  switch (column.type) {
    case 'table_column':
      return title(column.column);
    case 'arg':
      return `${title(column.argSetId)} ${column.argName}`;
    case 'expression':
      return column.title ?? `Expression ${column.id}`;
  }
}

// Each displayed column has two parts interacting with SQL: the expression
// and the alias. They are the same for simple columns, but different for
// argument columns: expression is the `extract_arg` call, and alias is the
// name of the final column.

// Expression: name for the simple columns; extract_arg(arg_set_id, 'foo') for
// the argument columns.
export function columnSQLExpression(column: Column): string {
  switch (column.type) {
    case 'table_column':
      return column.column.name;
    case 'arg':
      const columnName = column.argSetId.name;
      const argName = sqliteString(column.argName);
      return `extract_arg(${columnName}, ${argName})`;
    case 'expression':
      return `(${column.expression})`;
  }
}

// Alias: name for the simple columns; arg_foo for the argument columns.
export function columnSQLAlias(column: Column): string {
  // Escape symbols (.[]) that are not allowed in SQL identifiers.
  const sanitise = (name: string) => name.replace(/\.|\[|\]|\s|\(|\)/g, '_');
  switch (column.type) {
    case 'table_column':
      return column.column.name;
    case 'arg':
      return `__arg_${sanitise(column.argName)}`;
    case 'expression':
      return `__expr_${column.id}`;
  }
}

export type SQLProjection = {
  expression: string,
  alias?: string,
}

function simpleProjection(name: string):
    SQLProjection {
      return {expression: name};
    }

export function formatSQLProjection(projection: SQLProjection):
    string {
      if (projection.alias === undefined) return projection.expression;
      return `${projection.expression} as ${projection.alias}`;
    }

export function getAliasForSQLProjection(projection: SQLProjection):
    string {
      if (projection.alias !== undefined) return projection.alias;
      return projection.expression;
    }

// Returns a list of projections (i.e. parts of the SELECT clause) that should
// be added to the query fetching the data to be able to display the given
// column (e.g. `foo` or `f(bar) as baz`).
// Some table columns are backed by multiple SQL columns (e.g. slice_id is
// backed by id, ts, dur and track_id), so we need to return a list.
export function sqlProjectionsForColumn(column: Column): SQLProjection[] {
  switch (column.type) {
    case 'table_column':
      const c = column.column;
      if (c.type === 'slice_id') {
        return [
          simpleProjection(c.name),
          simpleProjection(c.ts),
          simpleProjection(c.dur),
          simpleProjection(c.trackId)
        ];
      } else if (c.type === 'thread_state_id') {
        return [
          simpleProjection(c.name),
          simpleProjection(c.ts),
          simpleProjection(c.dur),
          simpleProjection(c.utid)
        ];
      } else {
        return [simpleProjection(c.name)];
      }
    case 'arg':
      return [
        {expression: columnSQLExpression(column), alias: columnSQLAlias(column)}
      ];
    case 'expression':
      return [{expression: column.expression, alias: columnSQLAlias(column)}];
  }
}