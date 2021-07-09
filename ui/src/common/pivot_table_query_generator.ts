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

interface AggregationAttrs {
  tableName: string;
  colName: string;
  aggFunction: string;
}

interface PivotAttrs {
  tableName: string;
  colName: string;
}

interface SelectedColumnsAttrs {
  aggregationFunction: string;
  tableName: string;
  columnName: string;
}

export class PivotTableQueryGenerator {
  private selectedPivots: PivotAttrs[] = [];
  private selectedAggregations: AggregationAttrs[] = [];

  private generateJoinQuery(): string {
    let joinQuery = 'SELECT ';
    const pivotCols = [];
    for (let i = 0; i < this.selectedPivots.length; ++i) {
      pivotCols.push(`${this.selectedPivots[i].tableName}.${
          this.selectedPivots[i].colName} AS ${
          this.selectedPivots[i].tableName}_${this.selectedPivots[i].colName}`);
    }
    joinQuery += pivotCols.join(',');
    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      aggCols.push(`${this.selectedAggregations[i].tableName}.${
          this.selectedAggregations[i].colName} AS ${
          this.selectedAggregations[i].tableName}_${
          this.selectedAggregations[i].colName}`);
    }
    joinQuery += `${
        this.selectedPivots.length > 0 && this.selectedAggregations.length > 0 ?
            ',' :
            ''}${aggCols.join(',')} FROM slice WHERE slice.dur != -1`;
    return joinQuery;
  }

  private generateAggregationQuery(): string {
    // No need for this query if there are no aggregations.
    if (this.selectedAggregations.length === 0) return this.generateJoinQuery();
    let aggQuery = 'SELECT ';
    const pivotCols = [];
    for (let i = 0; i < this.selectedPivots.length; ++i) {
      pivotCols.push(`${this.selectedPivots[i].tableName}_${
          this.selectedPivots[i].colName}`);
    }
    aggQuery += pivotCols.join(',');
    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      if (this.selectedPivots.length > 0) {
        for (let j = 0; j < this.selectedPivots.length; ++j) {
          aggCols.push(`${this.selectedAggregations[i].aggFunction}(${
              this.selectedAggregations[i].tableName}_${
              this.selectedAggregations[i].colName}) OVER (PARTITION BY ${
              this.selectedPivots
                  .slice(0, j + 1)  // Partition over all pivots untill j.
                  .map(pivot => `${pivot.tableName}_${pivot.colName}`)
                  .join(',')}) AS ${this.selectedAggregations[i].aggFunction}_${
              this.selectedAggregations[i].tableName}_${
              this.selectedAggregations[i].colName}_${j + 1}`);
        }
      } else {  // Don't partition over pivots if there are no pivots.
        aggCols.push(`${this.selectedAggregations[i].aggFunction}(${
            this.selectedAggregations[i].tableName}_${
            this.selectedAggregations[i].colName}) AS ${
            this.selectedAggregations[i].aggFunction}_${
            this.selectedAggregations[i].tableName}_${
            this.selectedAggregations[i].colName}`);
      }
    }
    aggQuery += `${
        this.selectedPivots.length > 0 && this.selectedAggregations.length > 0 ?
            ',' :
            ''}${aggCols.join(',')} FROM (${this.generateJoinQuery()})`;
    return aggQuery;
  }

  // Split all selected columns into pivots and aggregations.
  private splitSelectedColumns(selectedColumns: SelectedColumnsAttrs[]) {
    this.selectedPivots = [];
    this.selectedAggregations = [];
    for (let i = 0; i < selectedColumns.length; ++i) {
      if (selectedColumns[i].aggregationFunction === 'NONE') {
        this.selectedPivots.push({
          tableName: selectedColumns[i].tableName,
          colName: selectedColumns[i].columnName
        });
      } else {
        this.selectedAggregations.push({
          aggFunction: selectedColumns[i].aggregationFunction,
          tableName: selectedColumns[i].tableName,
          colName: selectedColumns[i].columnName
        });
      }
    }
  }

  generateQuery(selectedColumns: SelectedColumnsAttrs[]): string {
    if (selectedColumns.length === 0) return '';
    this.splitSelectedColumns(selectedColumns);
    let query = 'SELECT ';
    const pivotCols = [];
    for (let i = 0; i < this.selectedPivots.length; ++i) {
      pivotCols.push(`${this.selectedPivots[i].tableName}_${
          this.selectedPivots[i].colName}`);
    }
    query += pivotCols.join(',');
    const aggCols = [];
    for (let i = 0; i < this.selectedAggregations.length; ++i) {
      if (this.selectedPivots.length) {
        for (let j = 0; j < this.selectedPivots.length; ++j) {
          aggCols.push(`${this.selectedAggregations[i].aggFunction}_${
              this.selectedAggregations[i].tableName}_${
              this.selectedAggregations[i].colName}_${j + 1}`);
        }
      } else {
        aggCols.push(`${this.selectedAggregations[i].aggFunction}_${
            this.selectedAggregations[i].tableName}_${
            this.selectedAggregations[i].colName}`);
      }
    }
    query += `${
        this.selectedPivots.length > 0 && this.selectedAggregations.length > 0 ?
            ',' :
            ''}${aggCols.join(',')} FROM (${
        this.generateAggregationQuery()}) GROUP BY `;
    const groupByQuery = [];
    for (let i = 1;
         i <= this.selectedPivots.length + this.selectedAggregations.length;
         ++i) {
      groupByQuery.push(i);
    }
    query += groupByQuery.join(',');
    return query;
  }
}