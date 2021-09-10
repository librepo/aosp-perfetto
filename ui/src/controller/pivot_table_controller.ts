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

import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {
  AggregationAttrs,
  AVAILABLE_AGGREGATIONS,
  AVAILABLE_TABLES,
  PivotAttrs,
  PivotTableQueryResponse,
  RowAttrs,
  SLICE_STACK_COLUMN,
  SLICE_STACK_HELPER_COLUMNS,
} from '../common/pivot_table_data';
import {
  getAggregationAlias,
  getHiddenPivotAlias,
  getPivotAlias,
  PivotTableQueryGenerator
} from '../common/pivot_table_query_generator';
import {
  QueryResponse,
  runQuery,
} from '../common/queries';
import {Row} from '../common/query_result';
import {PivotTableHelper} from '../frontend/pivot_table_helper';
import {publishPivotTableHelper, publishQueryResult} from '../frontend/publish';

import {Controller} from './controller';
import {globals} from './globals';

export interface PivotTableControllerArgs {
  pivotTableId: string;
  engine: Engine;
}

function getExpandableColumn(pivotTableId: string, columns: string[]): string|
    undefined {
  const pivotTable = globals.state.pivotTable[pivotTableId];
  const lastQueriedPivotIdx =
      columns.length - pivotTable.selectedAggregations.length - 1;
  if (lastQueriedPivotIdx < 0) {
    return undefined;
  }
  const selectedPivots = pivotTable.selectedPivots;
  const lastPivot = getPivotAlias(selectedPivots[selectedPivots.length - 1]);
  if (columns[lastQueriedPivotIdx] !== lastPivot) {
    return columns[lastQueriedPivotIdx];
  }
  return undefined;
}

function getRowWhereFilters(
    pivotTableId: string,
    columns: string[],
    row: Row,
    columnIdx: number,
    parentRow?: RowAttrs) {
  const selectedPivots = globals.state.pivotTable[pivotTableId].selectedPivots;
  let whereFilters = new Map();

  // Add all the row's parent whereFilers.
  if (parentRow) {
    whereFilters = new Map(parentRow.whereFilters);
  }

  // Add whereFilters for all the queried pivots.
  for (const column of columns) {
    const pivot =
        selectedPivots.find(element => getPivotAlias(element) === column);
    if (pivot !== undefined && !pivot.isStackPivot) {
      if (row[column]!.toString() === 'NULL') {
        whereFilters.set(
            column, `${pivot.tableName}.${pivot.columnName} IS NULL`);
      } else {
        whereFilters.set(
            column,
            `CAST(${pivot.tableName}.${pivot.columnName} AS TEXT) = '${
                row[column]!.toString()}'`);
      }
    }
  }

  // Add stack columns whereFilters.
  if (selectedPivots[columnIdx] !== undefined &&
      selectedPivots[columnIdx].isStackPivot) {
    for (const column of SLICE_STACK_HELPER_COLUMNS) {
      const tableName = selectedPivots[columnIdx].tableName;
      const columnName = getHiddenPivotAlias(
          {tableName, columnName: column, isStackPivot: false});
      whereFilters.set(
          columnName,
          `CAST(${tableName}.${column} AS TEXT) = '${
              row[columnName]?.toString()}'`);
    }
  }
  return whereFilters;
}

function getPivotTableQueryResponseRows(
    pivotTableId: string,
    rows: Row[],
    columns: string[],
    columnIdx: number,
    parentRow?: RowAttrs) {
  const selectedPivots = globals.state.pivotTable[pivotTableId].selectedPivots;

  const expandableColumns = new Set<string>();
  if (selectedPivots[columnIdx] !== undefined &&
      selectedPivots[columnIdx].isStackPivot) {
    expandableColumns.add(getPivotAlias(selectedPivots[columnIdx]));
  }
  const expandableColumn = getExpandableColumn(pivotTableId, columns);
  if (expandableColumn !== undefined) {
    expandableColumns.add(expandableColumn);
  }

  const newRows: RowAttrs[] = [];
  for (const row of rows) {
    newRows.push({
      row,
      expandableColumns,
      depth: 0,
      whereFilters:
          getRowWhereFilters(pivotTableId, columns, row, columnIdx, parentRow),
      expandedRows: new Map()
    });
  }
  return newRows;
}

function getPivotTableQueryResponse(
    pivotTableId: string,
    queryResp: QueryResponse,
    columnIdx: number,
    parentRow?: RowAttrs): PivotTableQueryResponse {
  const columns = [];
  const pivotTable = globals.state.pivotTable[pivotTableId];

  for (let i = 0; i < pivotTable.selectedPivots.length; ++i) {
    const pivot = pivotTable.selectedPivots[i];
    columns.push({
      name: getPivotAlias(pivot),
      index: i,
      tableName: pivot.tableName,
      columnName: pivot.columnName,
      isStackColumn: pivot.isStackPivot
    });
  }

  for (let i = 0; i < pivotTable.selectedAggregations.length; ++i) {
    const aggregation = pivotTable.selectedAggregations[i];
    columns.push({
      name: getAggregationAlias(aggregation),
      index: i,
      tableName: aggregation.tableName,
      columnName: aggregation.columnName,
      aggregation: aggregation.aggregation,
      order: aggregation.order,
      isStackColumn: false
    });
  }

  return {
    columns,
    rows: getPivotTableQueryResponseRows(
        pivotTableId, queryResp.rows, queryResp.columns, columnIdx, parentRow),
    error: queryResp.error,
    durationMs: queryResp.durationMs
  };
}

function getRowInPivotTableQueryResponse(
    queryResp: PivotTableQueryResponse,
    rowIndices: number[],
    expandedRowColumns: string[]) {
  if (rowIndices.length === 0) {
    throw new Error('Row indicies should have at least one index.');
  }

  let row = queryResp.rows[rowIndices[0]];

  // expandedRowColumns and rowIndices should refer to the same rows minus the
  // initial row index that specifies the row in the query response.
  if (rowIndices.length !== expandedRowColumns.length + 1) {
    throw Error(`expandedRowColumns length "${
        expandedRowColumns.length}" should be less than rowIndicies length "${
        rowIndices.length}" by one.`);
  }

  for (let i = 1; i < rowIndices.length; ++i) {
    const expandedRow = row.expandedRows.get(expandedRowColumns[i - 1]);
    if (expandedRow === undefined || expandedRow.rows.length <= rowIndices[i]) {
      throw new Error(`Expanded row index "${rowIndices[i]}" at row column "${
          expandedRowColumns[i - 1]}" is out of bounds.`);
    }
    row = expandedRow.rows[rowIndices[i]];
  }
  return row;
}

function getDescendantRows(
    pivotTableId: string,
    respRows: Row[],
    parentRow: RowAttrs,
    columns: string[],
    columnIdx: number) {
  const selectedPivots = globals.state.pivotTable[pivotTableId].selectedPivots;

  const stackColumnTable = selectedPivots[columnIdx].tableName;

  const stackIdColumn = getHiddenPivotAlias({
    tableName: stackColumnTable,
    columnName: 'stack_id',
    isStackPivot: false
  });
  const parentStackIdColumn = getHiddenPivotAlias({
    tableName: stackColumnTable,
    columnName: 'parent_stack_id',
    isStackPivot: false
  });
  const depthColumn = getHiddenPivotAlias(
      {tableName: stackColumnTable, columnName: 'depth', isStackPivot: false});

  const stackColumn =
      getPivotAlias(selectedPivots[columnIdx]);  // name (stack) column.

  const parentDepth = Number(parentRow.row[depthColumn]?.toString());

  if (!Number.isInteger(parentDepth)) {
    throw Error('Parent row has undefined depth.');
  }
  const parentRowStackId = parentRow.row[stackIdColumn]?.toString();

  const newRows: Map<string, RowAttrs> = new Map();
  for (const row of respRows) {
    const depth = Number(row[depthColumn]?.toString());
    const stackId = row[stackIdColumn]?.toString();
    const parentStackId = row[parentStackIdColumn]?.toString();
    if (!Number.isInteger(depth)) {
      throw Error('Descendant result has undefined depth.');
    }
    if (!stackId || !parentStackId) {
      throw Error('Descendant result has undefined stack or parent stack id.');
    }

    const expandableColumns = new Set<string>();
    // Get expandable column after the stack column if exists.
    const expandableColumn = getExpandableColumn(pivotTableId, columns);
    if (expandableColumn !== undefined) {
      expandableColumns.add(expandableColumn);
    }

    const newRow = {
      row,
      isLoadingQuery: false,
      expandableColumns,
      depth: depth - parentDepth,
      whereFilters:
          getRowWhereFilters(pivotTableId, columns, row, columnIdx, parentRow),
      expandedRows: new Map()
    };

    if (newRows.has(parentStackId)) {
      const parent = newRows.get(parentStackId)!;
      let descendants = parent.expandedRows.get(stackColumn);
      if (descendants === undefined) {
        parent.expandedRows.set(stackColumn, {isExpanded: true, rows: []});
        descendants = parent.expandedRows.get(stackColumn);
      }
      descendants!.rows.push(newRow);
      parent.expandableColumns.add(stackColumn);

      // Unexpand if parent has more than one child.
      if (descendants!.rows.length > 1) {
        descendants!.isExpanded = false;
      }
    }
    newRows.set(stackId, newRow);
  }

  // Return only direct descendants of the parent row. The rest is nested inside
  // the descendants.
  return Array.from(newRows.values())
      .filter(
          row => row.row[parentStackIdColumn]?.toString() === parentRowStackId);
}

function selectedFromSlice(
    pivots: PivotAttrs[], aggregations: AggregationAttrs[]) {
  for (const pivot of pivots) {
    if (pivot.tableName === 'slice') {
      return true;
    }
  }

  for (const aggregation of aggregations) {
    if (aggregation.tableName === 'slice') {
      return true;
    }
  }

  return false;
}

export class PivotTableController extends Controller<'main'> {
  private pivotTableId: string;
  private pivotTableQueryGenerator = new PivotTableQueryGenerator();
  private engine: Engine;
  private queryResp?: PivotTableQueryResponse;

  constructor(args: PivotTableControllerArgs) {
    super('main');
    this.engine = args.engine;
    this.pivotTableId = args.pivotTableId;
    this.setup().then(() => {
      this.run();
    });
  }

  run() {
    const {requestedAction} = globals.state.pivotTable[this.pivotTableId];
    const pivotTable = globals.state.pivotTable[this.pivotTableId];
    if (!requestedAction) return;
    globals.dispatch(
        Actions.resetPivotTableRequest({pivotTableId: this.pivotTableId}));
    switch (requestedAction.action) {
      case 'DESCENDANTS':
        const descendantsAttrs = requestedAction.attrs;
        if (descendantsAttrs === undefined) {
          throw Error('No attributes provided for descendants query.');
        }
        if (this.queryResp === undefined) {
          throw Error(
              'Descendants query requested without setting the main query.');
        }

        const stackColumnName = getPivotAlias(
            pivotTable.selectedPivots[descendantsAttrs.columnIdx]);

        const ancestorRow = getRowInPivotTableQueryResponse(
            this.queryResp,
            descendantsAttrs.rowIndices,
            descendantsAttrs.expandedRowColumns);

        let hasDefinedHelperCols = true;
        for (const column of SLICE_STACK_HELPER_COLUMNS) {
          const columnName = getHiddenPivotAlias({
            tableName:
                pivotTable.selectedPivots[descendantsAttrs.columnIdx].tableName,
            columnName: column,
            isStackPivot: false
          });
          if (ancestorRow.row[columnName]!.toString() === 'NULL') {
            hasDefinedHelperCols = false;
            break;
          }
        }

        if (!hasDefinedHelperCols) {
          ancestorRow.expandedRows.set(
              stackColumnName, {isExpanded: true, rows: []});
          break;
        }

        // No need to query if the row has been expanded before.
        if (ancestorRow.expandedRows.has(stackColumnName)) {
          ancestorRow.expandedRows.get(stackColumnName)!.isExpanded = true;
          break;
        }

        // Slice returns an empty array if indexes are out of bounds.
        // Get stack pivot and the next pivot if exists.
        const descendantsPivots = pivotTable.selectedPivots.slice(
            descendantsAttrs.columnIdx, descendantsAttrs.columnIdx + 2);

        if (descendantsPivots.length === 0) {
          throw Error(
              `Descendant operation at column index "${
                  descendantsAttrs
                      .columnIdx}" should only be allowed if there are` +
              `are more columns to query.`);
        }

        const descendantsTmpWhereFilters = new Map(ancestorRow.whereFilters);

        // Remove stack related where filters (name, stack_id, depth,
        // parent_stack_id).
        getRowWhereFilters(
            this.pivotTableId,
            descendantsPivots.map(pivot => getPivotAlias(pivot)),
            ancestorRow.row,
            descendantsAttrs.columnIdx)
            .forEach((_, key) => descendantsTmpWhereFilters.delete(key));

        const descendantsWhereFilters =
            Array.from(descendantsTmpWhereFilters.values());

        // Add table-wide whereFilters.
        descendantsWhereFilters.push(...pivotTable.whereFilters);

        // Decide which descendant operator to use.
        let sliceTable = 'slice';
        const lastDescendantPivot =
            descendantsPivots[descendantsPivots.length - 1];
        if (lastDescendantPivot.columnName === 'id') {
          const idColumn = getPivotAlias(lastDescendantPivot);
          const id = ancestorRow.row[idColumn]?.toString();
          if (id === undefined) {
            throw Error(`${
                getPivotAlias(
                    pivotTable.selectedPivots[descendantsAttrs.columnIdx])} "${
                descendantsAttrs.value}" row has undefined slice id.`);
          }

          if (lastDescendantPivot.tableName === 'slice') {
            sliceTable = `descendant_slice(${id}) AS slice`;
          }
        } else {
          const stackIdColumn = getHiddenPivotAlias({
            tableName:
                pivotTable.selectedPivots[descendantsAttrs.columnIdx].tableName,
            columnName: 'stack_id',
            isStackPivot: false
          });
          const stackId = ancestorRow.row[stackIdColumn]?.toString();
          if (stackId === undefined) {
            throw Error(`${
                getPivotAlias(
                    pivotTable.selectedPivots[descendantsAttrs.columnIdx])} "${
                descendantsAttrs.value}" row has undefined stack id.`);
          }

          if (lastDescendantPivot.tableName === 'slice') {
            sliceTable = `descendant_slice_by_stack(${stackId}) AS slice`;
          }
        }

        if (selectedFromSlice(
                descendantsPivots, pivotTable.selectedAggregations)) {
          descendantsWhereFilters.push('slice.dur != -1');
        }

        // Query the descendants and the next column (if exists).
        const descendantsQuery = this.pivotTableQueryGenerator.generateQuery(
            descendantsPivots,
            pivotTable.selectedAggregations,
            descendantsWhereFilters,
            sliceTable,
            /* isStackQuery = */ true);

        ancestorRow.loadingColumn = getPivotAlias(
            pivotTable.selectedPivots[descendantsAttrs.columnIdx]);

        runQuery(this.pivotTableId, descendantsQuery, this.engine)
            .then(resp => {
              // Query resulting from query generator should always be valid.
              if (resp.error) {
                throw Error(`Pivot table descendants query ${
                    descendantsQuery} resulted in SQL error: ${resp.error}`);
              }
              console.log(`Descendants query ${descendantsQuery} took ${
                  resp.durationMs} ms`);

              ancestorRow.expandedRows.set(stackColumnName, {
                isExpanded: true,
                rows: getDescendantRows(
                    this.pivotTableId,
                    resp.rows,
                    ancestorRow,
                    resp.columns,
                    descendantsAttrs.columnIdx)
              });
              ancestorRow.loadingColumn = undefined;

              this.queryResp!.durationMs += resp.durationMs;
            });
        break;

      case 'EXPAND':
        const expandAttrs = requestedAction.attrs;
        if (expandAttrs === undefined) {
          throw Error('No attributes provided for expand query.');
        }
        if (this.queryResp === undefined) {
          throw Error('Expand query requested without setting the main query.');
        }

        const expandColumnName =
            getPivotAlias(pivotTable.selectedPivots[expandAttrs.columnIdx]);

        const expandRow = getRowInPivotTableQueryResponse(
            this.queryResp,
            expandAttrs.rowIndices,
            expandAttrs.expandedRowColumns);

        // No need to query if the row has been expanded before.
        if (expandRow.expandedRows.has(expandColumnName)) {
          expandRow.expandedRows.get(expandColumnName)!.isExpanded = true;
          break;
        }

        // Add parent whereFilters.
        const expandWhereFilters = Array.from(expandRow.whereFilters.values());

        // Add table-wide whereFilters.
        expandWhereFilters.push(...pivotTable.whereFilters);

        // Query the column after the expanded column.
        // Slice returns an empty array if indexes are out of bounds.
        const expandPivots = pivotTable.selectedPivots.slice(
            expandAttrs.columnIdx + 1, expandAttrs.columnIdx + 2);

        if (expandPivots.length === 0) {
          throw Error(
              `Expand operation at column index "${
                  expandAttrs.columnIdx}" should only be allowed if there are` +
              `are more columns to query.`);
        }

        if (expandPivots[0].isStackPivot) {
          // Query the next column if expanding stack pivot.
          expandPivots.push(...pivotTable.selectedPivots.slice(
              expandAttrs.columnIdx + 2, expandAttrs.columnIdx + 3));

          // Only query top level slices.
          expandWhereFilters.push('slice.depth = 0');
        }

        if (selectedFromSlice(expandPivots, pivotTable.selectedAggregations)) {
          expandWhereFilters.push('slice.dur != -1');
        }

        const expandQuery = this.pivotTableQueryGenerator.generateQuery(
            expandPivots,
            pivotTable.selectedAggregations,
            expandWhereFilters,
            /* sliceTable = */ 'slice',
            /* isStackQuery = */ false);

        expandRow.loadingColumn =
            getPivotAlias(pivotTable.selectedPivots[expandAttrs.columnIdx]);

        runQuery(this.pivotTableId, expandQuery, this.engine).then(resp => {
          // Query resulting from query generator should always be valid.
          if (resp.error) {
            throw Error(`Pivot table expand query ${
                expandQuery} resulted in SQL error: ${resp.error}`);
          }
          console.log(`Expand query ${expandQuery} took ${resp.durationMs} ms`);

          expandRow.expandedRows.set(expandColumnName, {
            isExpanded: true,
            rows: getPivotTableQueryResponseRows(
                this.pivotTableId,
                resp.rows,
                resp.columns,
                expandAttrs.columnIdx + 1,
                expandRow)
          });
          expandRow.loadingColumn = undefined;

          this.queryResp!.durationMs += resp.durationMs;
        });
        break;

      case 'UNEXPAND':
        const unexpandAttrs = requestedAction.attrs;
        if (unexpandAttrs === undefined) {
          throw Error('No attributes provided for unexpand query.');
        }
        if (this.queryResp === undefined) {
          throw Error(
              'Unexpand query requested without setting the main query.');
        }

        const unexpandColumnName =
            getPivotAlias(pivotTable.selectedPivots[unexpandAttrs.columnIdx]);

        const unexpandRow = getRowInPivotTableQueryResponse(
            this.queryResp,
            unexpandAttrs.rowIndices,
            unexpandAttrs.expandedRowColumns);

        if (unexpandRow.expandedRows.has(unexpandColumnName)) {
          unexpandRow.expandedRows.get(unexpandColumnName)!.isExpanded = false;
        } else {
          throw Error('Unexpand request called on already undexpanded row.');
        }
        break;

      case 'QUERY':
        // Generates and executes new query based on selectedPivots and
        // selectedAggregations.

        // Query the first column.
        const pivots = pivotTable.selectedPivots.slice(0, 1);

        // Add table-wide whereFilters.
        const whereFilers = [...pivotTable.whereFilters];

        if (pivots.length > 0 && pivots[0].isStackPivot) {
          // Query the next column with the stack column.
          pivots.push(...pivotTable.selectedPivots.slice(1, 2));

          // Only query top level slices, descendants can be generated
          // when expanded.
          whereFilers.push(`${pivots[0].tableName}.depth = 0`);
        }

        if (selectedFromSlice(pivots, pivotTable.selectedAggregations)) {
          whereFilers.push('slice.dur != -1');
        }

        const query = this.pivotTableQueryGenerator.generateQuery(
            pivots,
            pivotTable.selectedAggregations,
            whereFilers,
            /* sliceTable = */ 'slice',
            /* isStackQuery = */ false);

        if (query !== '') {
          globals.dispatch(
              Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
          runQuery(this.pivotTableId, query, this.engine).then(resp => {
            // Query resulting from query generator should always be valid.
            if (resp.error) {
              throw Error(`Pivot table query ${query} resulted in SQL error: ${
                  resp.error}`);
            }

            console.log(`Query ${query} took ${resp.durationMs} ms`);
            const data = getPivotTableQueryResponse(this.pivotTableId, resp, 0);
            if (pivotTable.selectedAggregations.length > 0) {
              const totalAggQuery = this.pivotTableQueryGenerator.generateQuery(
                  /* pivots = */[],
                  pivotTable.selectedAggregations,
                  whereFilers,
                  /* sliceTable = */ 'slice',
                  /* isStackQuery = */ false);
              runQuery(this.pivotTableId, totalAggQuery, this.engine)
                  .then(totalAggResp => {
                    if (totalAggResp.error) {
                      throw Error(`Total aggregations query ${
                          totalAggQuery} resulted in SQL error: ${
                          totalAggResp.error}`);
                    }
                    console.log(`Total aggregations query ${
                        totalAggQuery} took ${totalAggResp.durationMs} ms`);
                    if (totalAggResp.rows.length === 0) {
                      throw Error(
                          'Total aggregations query resulted in 0 rows');
                    }

                    data.totalAggregations = totalAggResp.rows[0];

                    publishQueryResult({id: this.pivotTableId, data});

                    this.queryResp = data;
                    globals.dispatch(Actions.toggleQueryLoading(
                        {pivotTableId: this.pivotTableId}));
                  });
            } else {
              publishQueryResult({id: this.pivotTableId, data});

              this.queryResp = data;
              globals.dispatch(Actions.toggleQueryLoading(
                  {pivotTableId: this.pivotTableId}));
            }
          });
        } else {
          publishQueryResult({id: this.pivotTableId, data: undefined});
        }
        break;

      default:
        throw new Error(`Unexpected requested action ${requestedAction}`);
    }
  }

  private async setup(): Promise<void> {
    const pivotTable = globals.state.pivotTable[this.pivotTableId];
    const selectedPivots = pivotTable.selectedPivots;
    const selectedAggregations = pivotTable.selectedAggregations;
    let availableColumns = globals.state.pivotTableConfig.availableColumns;
    // No need to retrieve table columns if they are already stored.
    // Only needed when first pivot table is created.
    if (availableColumns === undefined) {
      availableColumns = [];
      for (const table of AVAILABLE_TABLES) {
        const columns = await this.getColumnsForTable(table);
        if (columns.length > 0) {
          availableColumns.push({tableName: table, columns});
        }
      }
      globals.dispatch(Actions.setAvailablePivotTableColumns(
          {availableColumns, availableAggregations: AVAILABLE_AGGREGATIONS}));
    }
    publishPivotTableHelper({
      id: this.pivotTableId,
      data: new PivotTableHelper(
          this.pivotTableId,
          availableColumns,
          AVAILABLE_AGGREGATIONS,
          selectedPivots,
          selectedAggregations)
    });
  }

  private async getColumnsForTable(tableName: string): Promise<string[]> {
    const query = `select * from ${tableName} limit 0;`;
    const resp = await runQuery(this.pivotTableId, query, this.engine);
    let columns = resp.columns;
    if (tableName === 'slice') {
      columns = columns.filter(
          column => column !== 'stack_id' && column !== 'parent_stack_id');
      columns.push(SLICE_STACK_COLUMN);
    }
    if (tableName === 'thread_slice') {
      columns = columns.filter(column => column.startsWith('thread_'));
    }
    return columns;
  }
}
