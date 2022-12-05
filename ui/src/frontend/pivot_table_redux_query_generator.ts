/*
 * Copyright (C) 2022 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

import {sqliteString, startFromUppercase} from '../base/string_utils';
import {
  Area,
  PivotTableReduxQuery,
  PivotTableReduxState,
} from '../common/state';
import {toNs} from '../common/time';
import {
  getSelectedTrackIds,
} from '../controller/aggregation/slice_aggregation_controller';

import {globals} from './globals';
import {
  Aggregation,
  AggregationFunction,
  RegularColumn,
  TableColumn,
  tableColumnEquals,
} from './pivot_table_redux_types';

export interface Table {
  name: string;
  columns: RegularColumn[];
}

// Small helper class to construct instances of Table more succinctly.
// Specifically, it helps to avoid typing the table name in every RegularColumn
// object added to a collection.
class TableBuilder {
  name: string;
  columns: RegularColumn[] = [];

  constructor(name: string) {
    this.name = name;
  }

  addColumn(name: string, readableName?: string) {
    this.columns.push({
      kind: 'regular',
      table: this.name,
      column: name,
      readableName: readableName ?? startFromUppercase(name.replace(/_/g, ' ')),
    });
  }

  add(column: RegularColumn) {
    this.columns.push(column);
  }

  build(): Table {
    return {
      name: this.name,
      columns: this.columns,
    };
  }
}

function buildTable(
    name: string, builderCallback: (builder: TableBuilder) => void): Table {
  const builder = new TableBuilder(name);
  builderCallback(builder);
  return builder.build();
}

export const sliceNameColumn: RegularColumn = {
  kind: 'regular',
  table: 'slice',
  column: 'name',
  readableName: 'Name',
};

export const sliceDurColumn: RegularColumn = {
  kind: 'regular',
  table: 'slice',
  column: 'dur',
  readableName: 'Duration',
};

export const sliceThreadDurColumn: RegularColumn = {
  kind: 'regular',
  table: 'slice',
  column: 'thread_dur',
  readableName: 'Thread duration',
};

export const sliceTable = buildTable('slice', (builder) => {
  builder.add(sliceNameColumn);
  builder.addColumn('category');
  builder.addColumn('ts', 'Timestamp');
  builder.add(sliceDurColumn);
  builder.addColumn('depth');
});

// Columns of `slice` table available for aggregation.
export const sliceAggregationColumns =
    buildTable('slice', (builder) => {
      builder.addColumn('ts', 'Timestamp');
      builder.add(sliceDurColumn);
      builder.addColumn('depth');
      builder.addColumn('thread_ts', 'Thread timestamp');
      builder.add(sliceThreadDurColumn);
      builder.addColumn('thread_instruction_count');
      builder.addColumn('thread_instruction_delta');
    }).columns;

// List of available tables to query, used to populate selectors of pivot
// columns in the UI.
export const tables: Table[] = [
  sliceTable,
  buildTable(
      'thread',
      (builder) => {
        builder.addColumn('name', 'Thread name');
        builder.addColumn('utid', 'Unique thread ID');
        builder.addColumn('tid', 'Thread ID');
      }),
  buildTable(
      'process',
      (builder) => {
        builder.addColumn('name', 'Process name');
        builder.addColumn('upid', 'Unique process ID');
        builder.addColumn('pid', 'Process ID');
        builder.addColumn('uid', 'User ID');
      }),
];

function outerAggregation(fn: AggregationFunction): AggregationFunction {
  if (fn === 'COUNT') {
    return 'SUM';
  }
  return fn;
}

// Exception thrown by query generator in case incoming parameters are not
// suitable in order to build a correct query; these are caught by the UI and
// displayed to the user.
export class QueryGeneratorError extends Error {}

// Internal column name for different rollover levels of aggregate columns.
function aggregationAlias(aggregationIndex: number): string {
  return `agg_${aggregationIndex}`;
}

export function areaFilter(area: Area): string {
  return `
    ts + dur > ${toNs(area.startSec)}
    and ts < ${toNs(area.endSec)}
    and track_id in (${getSelectedTrackIds(area).join(', ')})
  `;
}

export function expression(column: TableColumn): string {
  switch (column.kind) {
    case 'regular':
      return column.column;
    case 'argument':
      return extractArgumentExpression(column.argument);
  }
}

function aggregationExpression(aggregation: Aggregation): string {
  if (aggregation.aggregationFunction === 'COUNT') {
    return 'COUNT()';
  }
  return `${aggregation.aggregationFunction}(${
      expression(aggregation.column)})`;
}

export function extractArgumentExpression(argument: string, table?: string) {
  const prefix = table === undefined ? '' : `${table}.`;
  return `extract_arg(${prefix}arg_set_id, ${sqliteString(argument)})`;
}

function generateInnerQuery(
    pivots: TableColumn[],
    aggregations: Aggregation[],
    includeTrack: boolean,
    area: Area,
    constrainToArea: boolean): {query: string, groupByColumns: string[]} {
  const aggregationColumns: string[] = [];

  for (let i = 0; i < aggregations.length; i++) {
    aggregationColumns.push(
        `${aggregationExpression(aggregations[i])} as ${aggregationAlias(i)}`);
  }

  const selectColumns: string[] = [];
  const groupByColumns: string[] = [];

  let argumentCount = 0;
  for (const column of pivots) {
    switch (column.kind) {
      case 'regular': {
        selectColumns.push(column.column);
        groupByColumns.push(column.column);
        break;
      }
      case 'argument': {
        const alias = `pivot_argument_${argumentCount++}`;
        selectColumns.push(
            `${extractArgumentExpression(column.argument)} as ${alias}`);
        groupByColumns.push(alias);
        break;
      }
    }
  }
  if (includeTrack) {
    selectColumns.push('track_id');
  }

  const query = `
    select
      ${selectColumns.concat(aggregationColumns).join(',\n')}
    from slice
    ${(constrainToArea ? `where ${areaFilter(area)}` : '')}
    group by ${
      groupByColumns.concat(includeTrack ? ['track_id'] : []).join(', ')}
  `;

  return {query, groupByColumns};
}

export function aggregationIndex(pivotColumns: number, aggregationNo: number) {
  return pivotColumns + aggregationNo;
}

export function generateQueryFromState(
    state: PivotTableReduxState,
    ): PivotTableReduxQuery {
  if (state.selectionArea === undefined) {
    throw new QueryGeneratorError('Should not be called without area');
  }

  const sliceTableAggregations = [...state.selectedAggregations.values()];
  if (sliceTableAggregations.length === 0) {
    throw new QueryGeneratorError('No aggregations selected');
  }

  const nonSlicePivots = state.selectedPivots;
  const slicePivots = state.selectedSlicePivots;
  if (slicePivots.length === 0 && nonSlicePivots.length === 0) {
    throw new QueryGeneratorError('No pivots selected');
  }

  const outerAggregations = [];
  const innerQuery = generateInnerQuery(
      slicePivots,
      sliceTableAggregations,
      nonSlicePivots.length > 0,
      globals.state.areas[state.selectionArea.areaId],
      state.constrainToArea);

  const prefixedSlicePivots =
      innerQuery.groupByColumns.map((p) => `preaggregated.${p}`);
  const renderedNonSlicePivots =
      nonSlicePivots.map((pivot) => `${pivot.table}.${pivot.column}`);
  const sortCriteria =
      globals.state.nonSerializableState.pivotTableRedux.sortCriteria;
  const sortClauses: string[] = [];
  for (let i = 0; i < sliceTableAggregations.length; i++) {
    const agg = `preaggregated.${aggregationAlias(i)}`;
    const fn = outerAggregation(sliceTableAggregations[i].aggregationFunction);
    outerAggregations.push(`${fn}(${agg}) as ${aggregationAlias(i)}`);

    if (sortCriteria !== undefined &&
        tableColumnEquals(
            sliceTableAggregations[i].column, sortCriteria.column)) {
      sortClauses.push(`${aggregationAlias(i)} ${sortCriteria.order}`);
    }
  }

  const joins = `
    left join thread_track on thread_track.id = preaggregated.track_id
    left join thread using (utid)
    left join process using (upid)
  `;

  const text = `
    select
      ${
      renderedNonSlicePivots.concat(prefixedSlicePivots, outerAggregations)
          .join(',\n')}
    from (
      ${innerQuery.query}
    ) preaggregated
    ${nonSlicePivots.length > 0 ? joins : ''}
    group by ${renderedNonSlicePivots.concat(prefixedSlicePivots).join(', ')}
    ${sortClauses.length > 0 ? ('order by ' + sortClauses.join(', ')) : ''}
  `;

  return {
    text,
    metadata: {
      pivotColumns: (nonSlicePivots as TableColumn[]).concat(slicePivots),
      aggregationColumns: sliceTableAggregations,
    },
  };
}
