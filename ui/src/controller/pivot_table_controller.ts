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
import {rawQueryResultColumns, rawQueryResultIter, Row} from '../common/protos';
import {QueryResponse} from '../common/queries';
import {slowlyCountRows} from '../common/query_iterator';

import {Controller} from './controller';
import {globals} from './globals';

const AVAILABLE_TABLES = ['slice'];
const AVAILABLE_AGGREGATIONS = ['COUNT', 'SUM', 'AVG', 'MIN', 'MAX'];

export interface PivotTableControllerArgs {
  pivotTableId: string;
  engine: Engine;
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
      case 'ADD':
        if (globals.state.pivotTable[this.pivotTableId].isPivot) {
          globals.dispatch(Actions.addRequestedPivotTablePivot(
              {pivotTableId: this.pivotTableId}));
        } else {
          globals.dispatch(Actions.addRequestedPivotTableAggregation(
              {pivotTableId: this.pivotTableId}));
        }
        break;

      case 'REMOVE':
        if (globals.state.pivotTable[this.pivotTableId].isPivot) {
          globals.dispatch(Actions.removeRequestedPivotTablePivot(
              {pivotTableId: this.pivotTableId}));
        } else {
          globals.dispatch(Actions.removeRequestedPivotTableAggregation(
              {pivotTableId: this.pivotTableId}));
        }
        break;

      case 'UPDATE':
        if (globals.state.pivotTable[this.pivotTableId]
                    .selectedPivots.length === 0 &&
            globals.state.pivotTable[this.pivotTableId]
                    .selectedAggregations.length ===
                0) {  // Remove table since no columns left.
          globals.dispatch(Actions.clearPivotTableColumns(
              {pivotTableId: this.pivotTableId}));
          break;
        }
        const query = this.pivotTableQueryGenerator.generateQuery(
            globals.state.pivotTable[this.pivotTableId].selectedPivots,
            globals.state.pivotTable[this.pivotTableId].selectedAggregations);
        if (query !== this.previousQuery) {
          this.runQuery(query).then(resp => {
            console.log(`Query ${query} took ${resp.durationMs} ms`);
            globals.dispatch(Actions.setPivotTableQueryResponse(
                {pivotTableId: this.pivotTableId, resp}));
          });
          this.previousQuery = query;
        }
        break;

      case 'CLEAR':
        globals.dispatch(
            Actions.clearPivotTableColumns({pivotTableId: this.pivotTableId}));
        break;

      default:
        throw new Error(`Unexpected state ${this.state}`);
    }
  }

  private async setup(): Promise<void> {
    if (globals.state.pivotTableConfig.availableColumns !== undefined) return;
    let totalColumnsCount = 0;
    for (let i = 0; i < AVAILABLE_TABLES.length; ++i) {
      const tableName = AVAILABLE_TABLES[i];
      const columns = await this.getColumnsForTable(tableName);
      totalColumnsCount += columns.length;
      if (columns.length > 0) this.availableColumns.push({tableName, columns});
    }
    globals.dispatch(Actions.setAvailablePivotTableColumns(
        {availableColumns: this.availableColumns, totalColumnsCount}));
    globals.dispatch(Actions.setAvailablePivotTableAggregations(
        {availableAggregations: AVAILABLE_AGGREGATIONS}));
  }

  private async getColumnsForTable(tableName: string): Promise<string[]> {
    const query = `select * from ${tableName} limit 0;`;
    const resp = await this.runQuery(query);
    return resp.columns;
  }

  private async runQuery(sqlQuery: string): Promise<QueryResponse> {
    const startMs = performance.now();
    const rawResult = await this.engine.uncheckedQuery(sqlQuery);
    const durationMs = performance.now() - startMs;
    const columns = rawQueryResultColumns(rawResult);
    const rows =
        PivotTableController.firstN<Row>(10000, rawQueryResultIter(rawResult));
    const result: QueryResponse = {
      id: this.pivotTableId,
      query: sqlQuery,
      durationMs,
      error: rawResult.error,
      totalRowCount: slowlyCountRows(rawResult),
      columns,
      rows,
    };
    return result;
  }

  private static firstN<T>(n: number, iter: IterableIterator<T>): T[] {
    const list = [];
    for (let i = 0; i < n; i++) {
      const {done, value} = iter.next();
      if (done) break;
      list.push(value);
    }
    return list;
  }
}
