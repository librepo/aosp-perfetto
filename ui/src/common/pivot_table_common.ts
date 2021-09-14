// Copyright (C) 2021 The Android Open Source Project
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

import {
  getAliasedPivotColumns,
  getHiddenPivotAlias
} from './pivot_table_query_generator';
import {Row} from './query_result';

export const AVAILABLE_TABLES = ['process', 'thread', 'slice', 'thread_slice'];
export const AVAILABLE_AGGREGATIONS = ['COUNT', 'SUM', 'AVG', 'MIN', 'MAX'];
export const SLICE_STACK_HELPER_COLUMNS =
    ['depth', 'stack_id', 'parent_stack_id'];
export const SLICE_STACK_COLUMN = 'name (stack)';
export const DEFAULT_PIVOT_TABLE_ID = 'pivot-table';
export const SLICE_AGGREGATION_PIVOT_TABLE_ID = 'pivot-table-slices';

export interface AggregationAttrs {
  tableName: string;
  columnName: string;
  aggregation: string;
  order: string;
}

export interface PivotAttrs {
  tableName: string;
  columnName: string;
  isStackPivot: boolean;
}

export interface TableAttrs {
  tableName: string;
  columns: string[];
}

export interface ColumnAttrs {
  name: string;
  index: number;
  tableName: string;
  columnName: string;
  aggregation?: string;
  order?: string;
  isStackColumn: boolean;
}

export interface RowAttrs {
  row: Row;
  expandableColumns: Set<string>;  // Columns at which the row can be expanded.
  expandedRows: Map<string, {
    isExpanded: boolean,
    rows: RowAttrs[]
  }>;  // Contains the expanded rows of each expanded expandableColumn.
  whereFilters: Map<string, string>;  // Where filters of each column that
                                      // joins the row with its parent.
  loadingColumn?: string;
  depth: number;
}

export interface SubQueryAttrs {
  rowIndices: number[];
  columnIdx: number;
  value: string;
  expandedRowColumns: string[];
}

export interface SubQueryAttrs {
  rowIndices: number[];
  columnIdx: number;
  value: string;
}

export interface PivotTableQueryResponse {
  columns: ColumnAttrs[];
  error?: string;
  durationMs: number;
  rows: RowAttrs[];
  totalAggregations?: Row;
}

export function isStackPivot(tableName: string, columnName: string) {
  if (tableName === 'slice' && columnName === SLICE_STACK_COLUMN) {
    return true;
  }
  return false;
}

export function getHiddenStackHelperColumns(pivot: PivotAttrs) {
  const hiddenColumns: Array<{pivotAttrs: PivotAttrs, columnAlias: string}> =
      [];
  if (pivot.tableName === 'slice') {
    for (const column of SLICE_STACK_HELPER_COLUMNS) {
      const pivotAttrs = {
        tableName: pivot.tableName,
        columnName: column,
        isStackPivot: false
      };
      hiddenColumns.push(
          {pivotAttrs, columnAlias: getHiddenPivotAlias(pivotAttrs)});
    }
  }
  return hiddenColumns;
}

export function removeHiddenAndAddStackColumns(
    tableName: string, columns: string[]) {
  if (tableName === 'slice') {
    columns = columns.filter(
        column => ['stack_id', 'parent_stack_id', 'cat', 'slice_id'].includes(
                      column) === false);
    columns.push(SLICE_STACK_COLUMN);
  }
  return columns;
}

export function getDescendantsTable(pivots: PivotAttrs[], stackId: string) {
  let descendantsTable = 'undefined_table';
  if (pivots.length > 0 && pivots[0].tableName === 'slice') {
    descendantsTable = `descendant_slice_by_stack(${stackId}) AS slice`;
  }
  return descendantsTable;
}

export function getStackColumn(pivot: PivotAttrs) {
  let column = {
    tableName: 'undefined_table',
    columnName: 'undefined_column',
    isStackPivot: false
  };
  if (pivot.tableName === 'slice') {
    column = {tableName: 'slice', columnName: 'stack_id', isStackPivot: false};
  }
  return column;
}

export function getParentStackColumn(pivot: PivotAttrs) {
  let column = {
    tableName: 'undefined_table',
    columnName: 'undefined_column',
    isStackPivot: false
  };
  if (pivot.tableName === 'slice') {
    column = {
      tableName: 'slice',
      columnName: 'parent_stack_id',
      isStackPivot: false
    };
  }
  return column;
}

export function getStackDepthColumn(pivot: PivotAttrs) {
  let column = {
    tableName: 'undefined_table',
    columnName: 'undefined_column',
    isStackPivot: false
  };
  if (pivot.tableName === 'slice') {
    column = {tableName: 'slice', columnName: 'depth', isStackPivot: false};
  }
  return column;
}

export function getParentStackWhereFilter(pivot: PivotAttrs, stackId: string) {
  const stackColumn = getStackColumn(pivot);
  return `${stackColumn.tableName}.${stackColumn.columnName} = ${stackId}`;
}

export function hasUndefinedStackColumns(
    pivots: PivotAttrs[], parentRow: RowAttrs) {
  const undefinedHelperCols = getAliasedPivotColumns(pivots).filter(
      pivotAlias => parentRow.row[pivotAlias.columnAlias] &&
          parentRow.row[pivotAlias.columnAlias]!.toString() === 'NULL');
  if (undefinedHelperCols.length > 0) {
    return true;
  }
  return false;
}
