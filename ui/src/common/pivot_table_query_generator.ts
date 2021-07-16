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

  private getPivotColumns(lastIndex: number): string[] {
    const pivotCols = [];
    for (let i = 0; i < lastIndex; ++i) {
      pivotCols.push(this.getPivotAlias(this.selectedPivots[i]));
    }
    return pivotCols;
  }

  private generateJoinQuery(): string {
    let joinQuery = 'SELECT\n';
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
    const pivotCols = this.getPivotColumns(this.selectedPivots.length);

    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      const aggColPrefix = `${this.selectedAggregations[i].aggregation}(${
          this.getAggregationAlias(this.selectedAggregations[i])})`;
      if (this.selectedPivots.length ===
          0) {  // Don't partition over pivots if there are no pivots.
        aggCols.push(`${aggColPrefix} AS ${
            this.getAggregationAlias(this.selectedAggregations[i])}`);
      } else {
        for (let j = 0; j < this.selectedPivots.length; ++j) {
          aggCols.push(`${aggColPrefix} OVER (PARTITION BY ${
              this.getPivotColumns(j + 1).join(',  ')}) AS ${
              this.getAggregationAlias(this.selectedAggregations[i], j + 1)}`);
        }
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
    if (pivots.length === 0 && aggregations.length === 0) {
      return '';
    }

    this.selectedPivots = pivots;
    this.selectedAggregations = aggregations;
    let query = '\nSELECT\n';
    const pivotCols = this.getPivotColumns(this.selectedPivots.length);

    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      if (this.selectedPivots.length) {
        for (let j = 0; j < this.selectedPivots.length; ++j) {
          aggCols.push(
              this.getAggregationAlias(this.selectedAggregations[i], j + 1));
        }
      } else {
        aggCols.push(this.getAggregationAlias(this.selectedAggregations[i]));
      }
    }

    query += pivotCols.concat(aggCols).join(',\n  ');
    query += '\n';
    query += 'FROM (\n';
    query += `${this.generateAggregationQuery()}`;
    query += ')\n';
    query += 'GROUP BY ';

    const groupByQuery = [];
    for (let i = 1;
         i <= this.selectedPivots.length + this.selectedAggregations.length;
         ++i) {
      groupByQuery.push(i);
    }
    query += groupByQuery.join(',  ');
    query += '\n';

    if (this.selectedAggregations.length > 0) {
      query += 'ORDER BY ';
      const orderByQuery = [];
      for (let i = 1; i <= this.selectedAggregations.length; ++i) {
        orderByQuery.push(`${i + this.selectedPivots.length} ${
            this.selectedAggregations[i - 1].order}`);
      }
      query += orderByQuery.join(',  ');
      query += '\n';
    }
    return query;
  }
}