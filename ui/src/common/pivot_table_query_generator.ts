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
  AggregationAttrs,
  JOIN_CONDITIONS,
  PivotAttrs,
  STACK_ADDITIONAL_COLUMNS
} from './pivot_table_data';

export function getPivotAlias(pivot: PivotAttrs): string {
  return `${pivot.tableName} ${pivot.columnName}`;
}

export function getAggregationAlias(aggregation: AggregationAttrs): string {
  return `${aggregation.tableName} ${aggregation.columnName} (${
      aggregation.aggregation})`;
}

export function getSqlPivotAlias(pivot: PivotAttrs): string {
  return `"${getPivotAlias(pivot)}"`;
}

export function getSqlAggregationAlias(aggregation: AggregationAttrs): string {
  return `"${getAggregationAlias(aggregation)}"`;
}

// Returns an array of pivot aliases along with any additional pivot aliases.
function getAliasedPivotColumns(pivots: PivotAttrs[]): string[] {
  const pivotCols = [];
  for (const pivot of pivots) {
    if (pivot.isStackPivot) {
      for (const additionalColumn of STACK_ADDITIONAL_COLUMNS) {
        pivotCols.push(getSqlPivotAlias({
          tableName: pivot.tableName,
          columnName: additionalColumn,
          isStackPivot: false
        }));
      }
    }
    pivotCols.push(getSqlPivotAlias(pivot));
  }
  return pivotCols;
}

export class PivotTableQueryGenerator {
  // Generates a query that selects all pivots and aggregations and joins any
  // tables needed by them together. All pivots are renamed into the format
  // tableName columnName and all aggregations are renamed into
  // tableName columnName (aggregation) (see getPivotAlias or
  // getAggregationAlias).
  private generateJoinQuery(
      pivots: PivotAttrs[], aggregations: AggregationAttrs[],
      whereFilters: string[], joinTables: string[]): string {
    let joinQuery = 'SELECT\n';

    const pivotCols = [];
    for (const pivot of pivots) {
      if (pivot.isStackPivot) {
        for (const additionalColumn of STACK_ADDITIONAL_COLUMNS) {
          pivotCols.push(
              `${pivot.tableName}.${additionalColumn} AS ` +
              `${getSqlPivotAlias({
                tableName: pivot.tableName,
                columnName: additionalColumn,
                isStackPivot: false
              })}`);
        }
      }
      pivotCols.push(
          `${pivot.tableName}.${pivot.columnName} AS ` +
          `${getSqlPivotAlias(pivot)}`);
    }

    const aggCols = [];
    for (const aggregation of aggregations) {
      aggCols.push(
          `${aggregation.tableName}.${aggregation.columnName} AS ` +
          `${getSqlAggregationAlias(aggregation)}`);
    }

    const tracks = `(
      SELECT
      track.id,
        process_track.upid,
        thread_track.utid
      FROM
      track LEFT JOIN
        thread_track ON thread_track.id = track.id LEFT JOIN
        process_track ON track.id = process_track.id
    ) AS tracks`;

    joinQuery += pivotCols.concat(aggCols).join(',\n  ');
    joinQuery += '\n';
    joinQuery += 'FROM\n';
    joinQuery += [tracks].concat(joinTables).join(' JOIN\n  ');
    joinQuery += '\n';
    joinQuery += 'ON\n';
    joinQuery += JOIN_CONDITIONS.join(' AND\n  ');
    joinQuery += '\n';
    joinQuery += 'WHERE\n';
    joinQuery += whereFilters.join(' AND\n  ');
    joinQuery += '\n';
    return joinQuery;
  }

  // Partitions the aggregations from the subquery generateJoinQuery over
  // all sets of appended pivots ({pivot1}, {pivot1, pivot2}, etc).
  private generateAggregationQuery(
      pivots: PivotAttrs[], aggregations: AggregationAttrs[],
      whereFilters: string[], joinTables: string[]): string {
    // No need for this query if there are no aggregations.
    if (aggregations.length === 0) {
      return this.generateJoinQuery(
          pivots, aggregations, whereFilters, joinTables);
    }

    let aggQuery = 'SELECT\n';
    const pivotCols = getAliasedPivotColumns(pivots);

    const aggCols = [];
    for (const aggregation of aggregations) {
      const aggColPrefix =
          `${aggregation.aggregation}(${getSqlAggregationAlias(aggregation)})`;

      if (pivots.length === 0) {
        // Don't partition over pivots if there are no pivots.
        aggCols.push(
            `${aggColPrefix} AS ${getSqlAggregationAlias(aggregation)}`);
        continue;
      }

      aggCols.push(
          `${aggColPrefix} OVER (PARTITION BY ` +
          `${pivotCols.join(',  ')}) AS ` +
          `${getSqlAggregationAlias(aggregation)}`);
    }

    aggQuery += pivotCols.concat(aggCols).join(',\n  ');
    aggQuery += '\n';
    aggQuery += 'FROM (\n';
    aggQuery +=
        this.generateJoinQuery(pivots, aggregations, whereFilters, joinTables);
    aggQuery += ')\n';
    return aggQuery;
  }

  // Takes a list of pivots and aggregations and generates a query that
  // extracts all pivots and aggregation partitions and groups by all
  // columns and orders by each aggregation as requested.
  generateQuery(
      pivots: PivotAttrs[], aggregations: AggregationAttrs[],
      whereFilters: string[], joinTables: string[],
      isStackQuery: boolean): string {
    // No need to generate query if there is no selected pivots or
    // aggregations.
    if (pivots.length === 0 && aggregations.length === 0) {
      return '';
    }

    let query = '\nSELECT\n';

    const pivotCols = getAliasedPivotColumns(pivots);
    const aggCols =
        aggregations.map(aggregation => getSqlAggregationAlias(aggregation));

    query += pivotCols.concat(aggCols).join(',\n  ');
    query += '\n';
    query += 'FROM (\n';
    query += this.generateAggregationQuery(
        pivots, aggregations, whereFilters, joinTables);
    query += ')\n';
    query += 'GROUP BY ';

    // Grouping by each pivot, additional pivots, and aggregations.
    const pivotsGroupBy = getAliasedPivotColumns(pivots);
    const aggregationsGroupBy =
        aggregations.map(aggregation => getSqlAggregationAlias(aggregation));
    query += pivotsGroupBy.concat(aggregationsGroupBy).join(',  ');
    query += '\n';

    const pivotsOrderBy = [];

    // Sort by depth first if generating a stack query.
    if (isStackQuery) {
      const stackPivot = pivots.find(element => element.isStackPivot);
      if (stackPivot === undefined) {
        throw Error('Stack query requested without stack pivot present.');
      }
      pivotsOrderBy.push(`${getSqlPivotAlias({
        tableName: stackPivot.tableName,
        columnName: 'depth',
        isStackPivot: false
      })} ASC`);
    }

    // For each aggregation we order by either 'DESC' or 'ASC' as
    // requested (DESC by default).
    const orderString = (aggregation: AggregationAttrs) =>
        `${getSqlAggregationAlias(aggregation)} ` +
        `${aggregation.order}`;
    const aggregationsOrderBy =
        aggregations.map(aggregation => orderString(aggregation));

    if (pivotsOrderBy.length + aggregationsOrderBy.length > 0) {
      query += 'ORDER BY ';
      query += pivotsOrderBy.concat(aggregationsOrderBy).join(',  ');
      query += '\n';
    }
    return query;
  }
}
