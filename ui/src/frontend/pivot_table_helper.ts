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
import {
  AggregationAttrs,
  PivotAttrs,
  TableAttrs
} from '../common/pivot_table_data';
import {globals} from './globals';

function equalTableAttrs(
    left: PivotAttrs|AggregationAttrs, right: PivotAttrs|AggregationAttrs) {
  if (left.columnName !== right.columnName) {
    return false;
  }

  if (left.tableName !== right.tableName) {
    return false;
  }

  if ('aggregation' in left && 'aggregation' in right) {
    if (left.aggregation !== right.aggregation) {
      return false;
    }
  }
  return true;
}

export class PivotTableHelper {
  availableColumns: TableAttrs[] = [];
  availableAggregations: string[] = [];
  selectedAggregations: AggregationAttrs[]|undefined = undefined;
  selectedPivots: PivotAttrs[]|undefined = undefined;
  isPivot = true;
  selectedColumnIndex: number|undefined = undefined;
  selectedAggregationIndex: number|undefined = undefined;

  initializePivotTable(
      availableColumns: TableAttrs[]|undefined,
      availableAggregations: string[]|undefined, selectedPivots: PivotAttrs[],
      selectedAggregations: AggregationAttrs[]) {
    if (availableColumns === undefined || availableAggregations === undefined) {
      return;
    }
    this.availableColumns = availableColumns;
    this.availableAggregations = availableAggregations;
    if (this.selectedAggregationIndex === undefined) {
      this.selectedAggregationIndex = 0;
    }
    if (this.selectedColumnIndex === undefined) {
      this.selectedColumnIndex = 0;
    }
    if (this.selectedPivots === undefined) {
      this.selectedPivots =
          selectedPivots.map(pivot => Object.assign({}, pivot));
    }
    if (this.selectedAggregations === undefined) {
      this.selectedAggregations = selectedAggregations.map(
          aggregation => Object.assign({}, aggregation));
    }
  }

  resetPivotTable() {
    this.selectedAggregations = this.selectedPivots =
        this.selectedAggregationIndex = this.selectedColumnIndex = undefined;
  }

  // Dictates if the selected indexes refer to a pivot or aggregation.
  togglePivotSelection() {
    this.isPivot = !this.isPivot;
  }

  setSelectedPivotTableColumnIndex(index: number) {
    if (!this.availableColumns || index >= this.getTotalColumnsCount()) {
      throw Error('Column selection out of bounds');
    }
    this.selectedColumnIndex = index;
  }

  setSelectedPivotTableAggregationIndex(index: number) {
    if (!this.availableAggregations ||
        index >= this.availableAggregations.length) {
      throw Error('Aggregation selection out of bounds');
    }
    this.selectedAggregationIndex = index;
  }

  // Get column attributes on selectedColumnIndex and
  // selectedAggregationIndex.
  getSelectedPivotTableColumnAttrs(): PivotAttrs|AggregationAttrs {
    let tableName, columnName;
    // Finds column index relative to its table.
    if (this.selectedColumnIndex === undefined) {
      throw Error('No column selected.');
    }
    if (this.selectedAggregationIndex === undefined) {
      throw Error('No aggregation selected.');
    }
    let colIdx = this.selectedColumnIndex;
    for (let i = 0; i < this.availableColumns.length; ++i) {
      if (colIdx < this.availableColumns[i].columns.length) {
        tableName = this.availableColumns[i].tableName;
        columnName = this.availableColumns[i].columns[colIdx];
        break;
      }
      colIdx -= this.availableColumns[i].columns.length;
    }
    if (tableName === undefined || columnName === undefined) {
      throw Error(
          'Pivot table selected column does not exist in availableColumns');
    }

    // Get aggregation if selected column is not a pivot, undefined otherwise.
    if (!this.isPivot) {
      const aggregation =
          this.availableAggregations[this.selectedAggregationIndex];
      return {tableName, columnName, aggregation};
    }

    return {tableName, columnName};
  }

  // Adds column based on selected index to selectedPivots or
  // selectedAggregations if it doesn't already exist, remove otherwise.
  updatePivotTableColumnOnSelectedIndex() {
    const columnAttrs = this.getSelectedPivotTableColumnAttrs();
    this.updatePivotTableColumnOnColumnAttributes(columnAttrs);
  }

  // Adds column based on column attributes to selectedPivots or
  // selectedAggregations if it doesn't already exist, remove otherwise.
  updatePivotTableColumnOnColumnAttributes(columnAttrs: PivotAttrs|
                                           AggregationAttrs) {
    let storage: Array<PivotAttrs|AggregationAttrs>|undefined;
    let attrs: PivotAttrs|AggregationAttrs;
    if ('aggregation' in columnAttrs) {
      storage = this.selectedAggregations;
      attrs = {
        tableName: columnAttrs.tableName,
        columnName: columnAttrs.columnName,
        aggregation: columnAttrs.aggregation,
        order: 'DESC'
      };
    } else {
      storage = this.selectedPivots;
      attrs = {
        tableName: columnAttrs.tableName,
        columnName: columnAttrs.columnName
      };
    }
    if (storage === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not assigned ' +
          'before update request');
    }
    const index =
        storage.findIndex(element => equalTableAttrs(element, columnAttrs));

    if (index === -1) {
      storage.push(attrs);
    } else {
      storage.splice(index, 1);
    }
  }

  clearPivotTableColumns() {
    this.selectedPivots = [];
    this.selectedAggregations = [];
  }

  // Changes aggregation sorting from DESC to ASC and vice versa.
  togglePivotTableAggregationSorting(columnAttrs: AggregationAttrs) {
    if (this.selectedAggregations === undefined) {
      throw Error(
          'SelectedAggregations was not initialized before sort request.');
    }
    const index = this.selectedAggregations.findIndex(
        element => equalTableAttrs(element, columnAttrs));
    if (index === -1) {
      throw Error(
          'Requested column to sort does not exist in selectedAggregations');
    }
    this.selectedAggregations[index].order =
        this.selectedAggregations[index].order === 'DESC' ? 'ASC' : 'DESC';
  }

  // Moves target column to the requested destination.
  reorderPivotTableDraggedColumn(
      targetColumnAttrs: PivotAttrs|AggregationAttrs,
      destinationColumnAttrs: PivotAttrs|AggregationAttrs) {
    const bothPivot = !('aggregation' in targetColumnAttrs) &&
        !('aggregation' in destinationColumnAttrs);
    const bothAgg = 'aggregation' in targetColumnAttrs &&
        'aggregation' in destinationColumnAttrs;

    // Cannot switch between pivots and aggregations.
    if (!bothPivot && !bothAgg) {
      return;
    }

    let storage: PivotAttrs[]|AggregationAttrs[]|undefined;
    if (bothPivot) {
      storage = this.selectedPivots;
    } else {
      storage = this.selectedAggregations;
    }

    if (storage === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not assigned ' +
          'before reorder request.');
    }
    const oldIndex = storage.findIndex(
        element => equalTableAttrs(element, targetColumnAttrs));

    const newIndex = storage.findIndex(
        element => equalTableAttrs(element, destinationColumnAttrs));

    const targetColumn = storage[oldIndex];
    storage.splice(oldIndex, 1);
    storage.splice(newIndex, 0, targetColumn);
  }

  queryPivotTableChanges(pivotTableId: string) {
    if (this.selectedAggregations === undefined ||
        this.selectedPivots === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not assigned ' +
          'before query request.');
    }
    globals.dispatch(Actions.setSelectedPivotsAndAggregations({
      pivotTableId,
      selectedPivots: this.selectedPivots,
      selectedAggregations: this.selectedAggregations
    }));
    globals.dispatch(
        Actions.setPivotTableRequest({pivotTableId, action: 'QUERY'}));
  }

  // Get total number of columns in all tables.
  getTotalColumnsCount() {
    let count = 0;
    for (const table of this.availableColumns) {
      count += table.columns.length;
    }
    return count;
  }
}
