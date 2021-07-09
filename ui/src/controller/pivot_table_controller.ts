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
import {rawQueryResultColumns} from '../common/protos';

import {Controller} from './controller';
import {globals} from './globals';

const AVAILABLE_TABLES = ['slice'];
// 'NONE' aggregation indicates a pivot.
const AVAILABLE_AGGREGATIONS = ['NONE', 'COUNT', 'SUM', 'AVG', 'MIN', 'MAX'];

export class PivotTableController extends Controller<'main'> {
  private pivotTableQueryGenerator = new PivotTableQueryGenerator();
  private engine: Engine;
  private availableColumns: Array<{tableName: string, columns: string[]}> = [];
  private previousQuery = '';

  constructor(args: {engine: Engine}) {
    super('main');
    this.engine = args.engine;
    this.setup().finally(() => {
      this.run();
    });
  }

  private async getColumnsForTable(tableName: string): Promise<string[]> {
    const query = `select * from ${tableName} limit 0;`;
    const res = await this.engine.uncheckedQuery(query);
    return rawQueryResultColumns(res);
  }

  private async setup(): Promise<void> {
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

  run() {
    const {requestedAction} = globals.state.pivotTable;
    if (!requestedAction) return;
    globals.dispatch(Actions.resetPivotTableColumnRequest({}));
    switch (requestedAction) {
      case 'UPDATE':
        const query = this.pivotTableQueryGenerator.generateQuery(
            globals.state.pivotTable.selectedColumns);
        if (query !== this.previousQuery) {
          this.previousQuery = query;
          globals.dispatch(Actions.executeQuery(
              {queryId: 'pivot-table-query', engineId: '0', query}));
        }
        break;

      case 'CLEAR':
        // Table will be removed by the PivotTable.
        this.previousQuery = '';
        break;

      default:
        throw new Error(`Unexpected state ${requestedAction}`);
    }
  }
}
