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
import {PivotTableQueryGenerator} from '../common/pivot_table_query_generator';
import {
  PivotTableQueryResponse,
  QueryResponse,
  runQuery,
} from '../common/queries';

import {Controller} from './controller';
import {globals} from './globals';

const AVAILABLE_TABLES = ['slice'];
const AVAILABLE_AGGREGATIONS = ['COUNT', 'SUM', 'AVG', 'MIN', 'MAX'];

export interface PivotTableControllerArgs {
  pivotTableId: string;
  engine: Engine;
}

function getPivotTableQueryResponse(
    pivotTableId: string, queryResp: QueryResponse): PivotTableQueryResponse {
  const columns = [];
  for (const column of queryResp.columns) {
    let tableName: string;
    let columnName: string;
    let aggregation: string|undefined;
    try {
      tableName = column.split(' ')[0];
      columnName = column.split(' ')[1];
      if (column.split(' ').length === 3) {
        aggregation = column.split(' ')[2].split('_')[0].replace(/[()]/g, '');
      }
    } catch {
      // Naming based on getPivotAlias and getAggregationAlias in
      // PivotTableQueryGenerator.
      throw Error(
          'Column name should at least include tableName and columnName' +
          ' separated by space');
    }

    let order = 'DESC';
    if (aggregation !== undefined) {
      const column =
          globals.state.pivotTable[pivotTableId].selectedAggregations.find(
              element => element.tableName === tableName &&
                  element.columnName === columnName &&
                  element.aggregation === aggregation);
      if (column === undefined) {
        throw Error(
            'Aggregation in query response not in selectedAggregations.');
      }
      order = column.order;
    }
    columns.push({name: column, tableName, columnName, aggregation, order});
  }

  return {
    columns,
    rows: queryResp.rows,
    error: queryResp.error,
    durationMs: queryResp.durationMs
  };
}

export class PivotTableController extends Controller<'main'> {
  private pivotTableQueryGenerator = new PivotTableQueryGenerator();
  private engine: Engine;
  private pivotTableId: string;
  private availableColumns: Array<{tableName: string, columns: string[]}> = [];
  private previousQuery = '';

  constructor(args: PivotTableControllerArgs) {
    super('main');
    this.engine = args.engine;
    this.pivotTableId = args.pivotTableId;
    this.setup().finally(() => {
      this.run();
    });
  }

  run() {
    const {requestedAction} = globals.state.pivotTable[this.pivotTableId];
    if (!requestedAction) return;
    globals.dispatch(
        Actions.resetPivotTableRequest({pivotTableId: this.pivotTableId}));

    switch (requestedAction) {
      case 'UPDATE':
        globals.dispatch(Actions.updatePivotTableColumnOnSelectedIndex(
            {pivotTableId: this.pivotTableId}));
        break;

      case 'QUERY':
        if (globals.state.pivotTable[this.pivotTableId]
                    .selectedPivots.length === 0 &&
            globals.state.pivotTable[this.pivotTableId]
                    .selectedAggregations.length === 0) {
          // Clear table since no columns left.
          globals.dispatch(Actions.setPivotTableRequest(
              {pivotTableId: this.pivotTableId, action: 'CLEAR'}));
          break;
        }
        // Generates and executes new query based on selectedPivots and
        // selectedAggregations.
        const query = this.pivotTableQueryGenerator.generateQuery(
            globals.state.pivotTable[this.pivotTableId].selectedPivots,
            globals.state.pivotTable[this.pivotTableId].selectedAggregations);
        if (query !== this.previousQuery) {
          globals.dispatch(
              Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
          runQuery(this.pivotTableId, query, this.engine).then(resp => {
            console.log(`Query ${query} took ${resp.durationMs} ms`);
            globals.dispatch(Actions.setPivotTableQueryResponse({
              pivotTableId: this.pivotTableId,
              resp: getPivotTableQueryResponse(this.pivotTableId, resp)
            }));
            globals.dispatch(
                Actions.toggleQueryLoading({pivotTableId: this.pivotTableId}));
          });
          this.previousQuery = query;
        }
        break;

      case 'CLEAR':
        this.previousQuery = '';
        globals.dispatch(
            Actions.clearPivotTableColumns({pivotTableId: this.pivotTableId}));
        break;

      default:
        throw new Error(`Unexpected requested action ${requestedAction}`);
    }
  }

  private async setup(): Promise<void> {
    // No need to retrieve table columns if they are already stored.
    // Only needed when first pivot table is created.
    if (globals.state.pivotTableConfig.availableColumns !== undefined) return;
    let totalColumnsCount = 0;
    for (let i = 0; i < AVAILABLE_TABLES.length; ++i) {
      const tableName = AVAILABLE_TABLES[i];
      const columns = await this.getColumnsForTable(tableName);
      totalColumnsCount += columns.length;
      if (columns.length > 0) this.availableColumns.push({tableName, columns});
    }
    globals.dispatch(Actions.setAvailablePivotTableColumns({
      availableColumns: this.availableColumns,
      totalColumnsCount,
      availableAggregations: AVAILABLE_AGGREGATIONS
    }));
  }

  private async getColumnsForTable(tableName: string): Promise<string[]> {
    const query = `select * from ${tableName} limit 0;`;
    const resp = await runQuery(this.pivotTableId, query, this.engine);
    return resp.columns;
  }
}
