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

export interface AggregationAttrs {
  tableName: string;
  columnName: string;
  aggregation: string;
  order: string;
}

export interface PivotAttrs {
  tableName: string;
  columnName: string;
}

export class PivotTableQueryGenerator {
  private selectedPivots: PivotAttrs[] = [];
  private selectedAggregations: AggregationAttrs[] = [];

  private getPivotAlias(pivot: PivotAttrs): string {
    return `${pivot.tableName}_${pivot.columnName}`;
  }

  private getAggregationAlias(aggregation: AggregationAttrs, index?: number):
      string {
    if (index === undefined) {
      return `${aggregation.aggregation}_${aggregation.tableName}_${
          aggregation.columnName}`;
    }
    return `${aggregation.aggregation}_${aggregation.tableName}_${
        aggregation.columnName}_${index}`;
  }

  private getAliasedPivotColumns(lastIndex: number): string[] {
    const pivotCols = [];
    for (let i = 0; i < lastIndex; ++i) {
      pivotCols.push(this.getPivotAlias(this.selectedPivots[i]));
    }
    return pivotCols;
  }

  private getAliasedAggregationColumns(): string[] {
    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      if (this.selectedPivots.length === 0) {
        aggCols.push(this.getAggregationAlias(this.selectedAggregations[i]));
        continue;
      }
      for (let j = 0; j < this.selectedPivots.length; ++j) {
        aggCols.push(
            this.getAggregationAlias(this.selectedAggregations[i], j + 1));
      }
    }
    return aggCols;
  }

  private generateJoinQuery(): string {
    let joinQuery = 'SELECT\n';

    // Select all pivots and aggregations and assign their aliases
    const pivotCols = [];
    for (let i = 0; i < this.selectedPivots.length; ++i) {
      pivotCols.push(`${this.selectedPivots[i].tableName}.${
          this.selectedPivots[i].columnName} AS ${
          this.getPivotAlias(this.selectedPivots[i])}`);
    }

    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      aggCols.push(`${this.selectedAggregations[i].tableName}.${
          this.selectedAggregations[i].columnName} AS ${
          this.getAggregationAlias(this.selectedAggregations[i])}`);
    }

    joinQuery += pivotCols.concat(aggCols).join(',\n  ');
    joinQuery += '\n';
    joinQuery += 'FROM slice WHERE slice.dur != -1\n';
    return joinQuery;
  }

  private generateAggregationQuery(): string {
    // No need for this query if there are no aggregations.
    if (this.selectedAggregations.length === 0) {
      return this.generateJoinQuery();
    }

    let aggQuery = 'SELECT\n';
    const pivotCols = this.getAliasedPivotColumns(this.selectedPivots.length);

    const aggCols = [];
    // Partition each aggregation over all sets of pivots starting from the
    // first pivot.
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      const aggColPrefix = `${this.selectedAggregations[i].aggregation}(${
          this.getAggregationAlias(this.selectedAggregations[i])})`;

      if (this.selectedPivots.length === 0) {
        // Don't partition over pivots if there are no pivots.
        aggCols.push(`${aggColPrefix} AS ${
            this.getAggregationAlias(this.selectedAggregations[i])}`);
        continue;
      }

      for (let j = 0; j < this.selectedPivots.length; ++j) {
        aggCols.push(`${aggColPrefix} OVER (PARTITION BY ${
            this.getAliasedPivotColumns(j + 1).join(',  ')}) AS ${
            this.getAggregationAlias(this.selectedAggregations[i], j + 1)}`);
      }
    }

    aggQuery += pivotCols.concat(aggCols).join(',\n  ');
    aggQuery += '\n';
    aggQuery += 'FROM (\n';
    aggQuery += `${this.generateJoinQuery()}`;
    aggQuery += ')\n';
    return aggQuery;
  }

  generateQuery(pivots: PivotAttrs[], aggregations: AggregationAttrs[]):
      string {
    // No need to generate query if there is no selected pivots or
    // aggregations.
    if (pivots.length === 0 && aggregations.length === 0) {
      return '';
    }
    this.selectedPivots = pivots;
    this.selectedAggregations = aggregations;

    let query = '\nSELECT\n';

    const pivotCols = this.getAliasedPivotColumns(this.selectedPivots.length);
    const aggCols = this.getAliasedAggregationColumns();

    query += pivotCols.concat(aggCols).join(',\n  ');
    query += '\n';
    query += 'FROM (\n';
    query += `${this.generateAggregationQuery()}`;
    query += ')\n';
    query += 'GROUP BY ';

    // Group by every pivot and aggregation partition.
    const aggPartitionNum = this.selectedAggregations.length *
        Math.max(this.selectedPivots.length, 1);
    const groupByQuery = new Array(this.selectedPivots.length + aggPartitionNum)
                             .fill(1)
                             .map((_, i) => i + 1)
                             .join(',  ');
    query += groupByQuery;
    query += '\n';

    // For each aggregation partition (found after pivot columns) we order by
    // either 'DESC' or 'ASC' as requested (DESC by default).
    if (this.selectedAggregations.length > 0) {
      query += 'ORDER BY ';
      const orderByQuery =
          new Array(aggPartitionNum)
              .fill(1)
              .map(
                  (_, i) => `${i + 1 + this.selectedPivots.length} ${
                      this
                          .selectedAggregations[Math.floor(
                              i / Math.max(this.selectedPivots.length, 1))]
                          .order}`)
              .join(',  ');
      query += orderByQuery;
      query += '\n';
    }
    return query;
  }
}