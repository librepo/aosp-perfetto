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

import {Row} from 'src/common/query_result';

import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {
  AVAILABLE_AGGREGATIONS,
  AVAILABLE_TABLES,
  PivotTableQueryResponse,
  RowAttrs,
  TableAttrs,
  WHERE_FILTERS
} from '../common/pivot_table_data';
import {
  getAggregationAlias,
  getPivotAlias,
  PivotTableQueryGenerator
} from '../common/pivot_table_query_generator';
import {
  QueryResponse,
  runQuery,
} from '../common/queries';
import {publishQueryResult} from '../frontend/publish';

import {Controller} from './controller';
import {globals} from './globals';

export interface PivotTableControllerArgs {
  pivotTableId: string;
  engine: Engine;
}

function getExpandablePosition(pivotTableId: string, columns: string[]) {
  const selectedPivots = globals.state.pivotTable[pivotTableId].selectedPivots;
  for (let i = 0; i < columns.length; ++i) {
    const index = selectedPivots.findIndex(
        element => getPivotAlias(element).slice(1, -1) === columns[i]);
    if (index >= 0 && index < selectedPivots.length - 1) {
      return index;
    }
  }
  return -1;
}

function getPivotTableQueryResponseRows(
    pivotTableId: string, rows: Row[], columns: string[]) {
  const newRows: RowAttrs[] = [];
  for (let i = 0; i < rows.length; ++i) {
    newRows.push({
      row: rows[i],
      isExpanded: false,
      expandablePosition: getExpandablePosition(pivotTableId, columns),
      rows: undefined
    });
  }
  return newRows;
}

function getPivotTableQueryResponse(
    pivotTableId: string, queryResp: QueryResponse): PivotTableQueryResponse {
  const columns = [];
  const pivotTable = globals.state.pivotTable[pivotTableId];

  for (const pivot of pivotTable.selectedPivots) {
    columns.push({name: getPivotAlias(pivot).slice(1, -1), attrs: pivot});
  }

  for (const aggregation of pivotTable.selectedAggregations) {
    columns.push({
      name: getAggregationAlias(aggregation).slice(1, -1),
      attrs: aggregation
    });
  }

  return {
    columns,
    rows: getPivotTableQueryResponseRows(
        pivotTableId, queryResp.rows, queryResp.columns),
    error: queryResp.error,
    durationMs: queryResp.durationMs
  };
}

function getRowInPivotTableQueryResponse(
    queryResp: PivotTableQueryResponse, rowIndices: number[]) {
  let row = queryResp.rows[rowIndices[0]];
  for (let i = 1; i < rowIndices.length; ++i) {
    row = row.rows![rowIndices[i]];
  }
  return row;
}

export class PivotTableController extends Controller<'main'> {
  private pivotTableQueryGenerator = new PivotTableQueryGenerator();
  private engine: Engine;
  private pivotTableId: string;
  private availableColumns: TableAttrs[] = [];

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
    const queryResp = pivotTable.queryResp;
    if (!requestedAction) return;
    globals.dispatch(
        Actions.resetPivotTableRequest({pivotTableId: this.pivotTableId}));
    switch (requestedAction.action) {
      case 'EXPAND':
        const expandAttrs = requestedAction.attrs as
            {rowIndices: number[], columnIdx: number, value: string};
        if (expandAttrs === undefined) {
          throw Error('No attributes provided for expand query.');
        }
        if (queryResp === undefined) {
          throw Error('Expand query requested without setting the main query.');
        }

        const expandRow =
            getRowInPivotTableQueryResponse(queryResp, expandAttrs.rowIndices);

        // No need to query if the row has been expanded before.
        if (expandRow.rows !== undefined) {
          expandRow.isExpanded = true;
          publishQueryResult({id: this.pivotTableId, data: queryResp});
          break;
        }
        const whereFilter = `CAST(${
            pivotTable.selectedPivots[expandAttrs.columnIdx].tableName}.${
            pivotTable.selectedPivots[expandAttrs.columnIdx]
                .columnName} AS varchar) = "${expandAttrs.value}"`;
        // Query the column after the expanded column.
        const expandQuery = this.pivotTableQueryGenerator.generateQuery(
            pivotTable.selectedPivots.slice(
                expandAttrs.columnIdx + 1, expandAttrs.columnIdx + 2),
            pivotTable.selectedAggregations,
            WHERE_FILTERS.concat(whereFilter));
        globals.dispatch(
            Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
        runQuery(this.pivotTableId, expandQuery, this.engine).then(resp => {
          console.log(`Expand query ${expandQuery} took ${resp.durationMs} ms`);
          if (resp.error) {
            throw Error('Pivot table expand query resulted in an error.');
          }
          expandRow.rows = getPivotTableQueryResponseRows(
              this.pivotTableId, resp.rows, resp.columns);
          expandRow.isExpanded = true;
          publishQueryResult({id: this.pivotTableId, data: queryResp});
          globals.dispatch(
              Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
        });
        break;

      case 'UNEXPAND':
        const unexpandAttrs = requestedAction.attrs as {rowIndices: number[]};
        if (unexpandAttrs === undefined) {
          throw Error('No attributes provided for unexpand query.');
        }
        if (queryResp === undefined) {
          throw Error(
              'Unexpand query requested without setting the main query.');
        }

        const unexpandRow = getRowInPivotTableQueryResponse(
            queryResp, unexpandAttrs.rowIndices);

        unexpandRow.isExpanded = false;
        publishQueryResult({id: this.pivotTableId, data: queryResp});
        break;

      case 'QUERY':
        // Generates and executes new query based on selectedPivots and
        // selectedAggregations.
        // Query the first column.
        const query = this.pivotTableQueryGenerator.generateQuery(
            pivotTable.selectedPivots.slice(0, 1),
            pivotTable.selectedAggregations,
            WHERE_FILTERS);
        if (query !== '') {
          globals.dispatch(
              Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
          runQuery(this.pivotTableId, query, this.engine).then(resp => {
            console.log(`Query ${query} took ${resp.durationMs} ms`);
            const data = getPivotTableQueryResponse(this.pivotTableId, resp);
            publishQueryResult({id: this.pivotTableId, data});
            globals.dispatch(Actions.setPivotTableQueryResponse(
                {pivotTableId: this.pivotTableId, resp: data}));
            globals.dispatch(
                Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
          });
        } else {
          globals.dispatch(Actions.setPivotTableQueryResponse(
              {pivotTableId: this.pivotTableId, resp: undefined}));
          publishQueryResult({id: this.pivotTableId, data: undefined});
        }
        break;

      default:
        throw new Error(`Unexpected requested action ${requestedAction}`);
    }
  }

  private async setup(): Promise<void> {
    // No need to retrieve table columns if they are already stored.
    // Only needed when first pivot table is created.
    if (globals.state.pivotTableConfig.availableColumns !== undefined) return;
    for (const table of AVAILABLE_TABLES) {
      const columns = await this.getColumnsForTable(table);
      if (columns.length > 0) {
        this.availableColumns.push({tableName: table, columns});
      }
    }
    globals.dispatch(Actions.setAvailablePivotTableColumns({
      availableColumns: this.availableColumns,
      availableAggregations: AVAILABLE_AGGREGATIONS
    }));
  }

  private async getColumnsForTable(tableName: string): Promise<string[]> {
    const query = `select * from ${tableName} limit 0;`;
    const resp = await runQuery(this.pivotTableId, query, this.engine);
    return resp.columns;
  }
}
