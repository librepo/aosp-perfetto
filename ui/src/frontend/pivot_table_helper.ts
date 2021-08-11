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

export function isAggregationAttrs(attrs: PivotAttrs|AggregationAttrs):
    attrs is AggregationAttrs {
  return (attrs as AggregationAttrs).aggregation !== undefined;
}

function equalTableAttrs(
    left: PivotAttrs|AggregationAttrs, right: PivotAttrs|AggregationAttrs) {
  if (left.columnName !== right.columnName) {
    return false;
  }

  if (left.tableName !== right.tableName) {
    return false;
  }

  if (isAggregationAttrs(left) && isAggregationAttrs(right)) {
    if (left.aggregation !== right.aggregation) {
      return false;
    }
  }
  return true;
}

export function getDataTransferType(isPivot: boolean) {
  let dataTransferType = 'perfetto/';
  if (isPivot) {
    dataTransferType += 'pivot-table-dragged-pivot';
  } else {
    dataTransferType += 'pivot-table-dragged-aggregation';
  }
  return dataTransferType;
}

export class PivotTableHelper {
  pivotTableId?: string = undefined;
  availableColumns: TableAttrs[] = [];
  availableAggregations: string[] = [];
  selectedAggregations?: AggregationAttrs[] = undefined;
  selectedPivots?: PivotAttrs[] = undefined;
  isPivot = true;
  selectedColumnIndex?: number = undefined;
  selectedAggregationIndex?: number = undefined;

  initializePivotTable(
      pivotTableId: string, selectedPivots: PivotAttrs[],
      selectedAggregations: AggregationAttrs[], availableColumns?: TableAttrs[],
      availableAggregations?: string[]) {
    if (availableColumns === undefined || availableAggregations === undefined) {
      return;
    }
    this.availableColumns = availableColumns;
    this.availableAggregations = availableAggregations;
    if (this.selectedColumnIndex === undefined) {
      this.isPivot = true;
      this.selectedColumnIndex = 0;
    }
    if (this.selectedAggregationIndex === undefined) {
      this.selectedAggregationIndex = 0;
    }
    if (this.selectedPivots === undefined ||
        this.pivotTableId !== pivotTableId) {
      this.selectedPivots =
          selectedPivots.map(pivot => Object.assign({}, pivot));
    }
    if (this.selectedAggregations === undefined ||
        this.pivotTableId !== pivotTableId) {
      this.selectedAggregations = selectedAggregations.map(
          aggregation => Object.assign({}, aggregation));
    }
    this.pivotTableId = pivotTableId;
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
      throw Error(`Selected column index "${index}" out of bounds.`);
    }
    this.selectedColumnIndex = index;
  }

  setSelectedPivotTableAggregationIndex(index: number) {
    if (!this.availableAggregations ||
        index >= this.availableAggregations.length) {
      throw Error(`Selected aggregation index "${index}" out of bounds.`);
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
          'Pivot table selected column does not exist in availableColumns.');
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
    if (isAggregationAttrs(columnAttrs)) {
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
          'SelectedPivots or SelectedAggregations was not initialized ' +
          'before update request.');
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
  togglePivotTableAggregationSorting(index: number) {
    if (this.selectedAggregations === undefined) {
      throw Error(
          'SelectedAggregations was not initialized before sort request.');
    }
    if (index < 0 || index >= this.selectedAggregations.length) {
      throw Error(`Column index "${index}" is out of bounds.`);
    }
    this.selectedAggregations[index].order =
        this.selectedAggregations[index].order === 'DESC' ? 'ASC' : 'DESC';
  }

  // Moves target column to the requested destination.
  reorderPivotTableDraggedColumn(
      isPivot: boolean, targetColumnIdx: number, destinationColumnIdx: number) {
    let storage;
    if (isPivot) {
      storage = this.selectedPivots;
    } else {
      storage = this.selectedAggregations;
    }

    if (storage === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not initialized ' +
          'before order request.');
    }

    if (targetColumnIdx < 0 || targetColumnIdx >= storage.length) {
      throw Error(`Target column index "${targetColumnIdx}" out of bounds.`);
    }
    if (destinationColumnIdx < 0 || destinationColumnIdx >= storage.length) {
      throw Error(
          `Destination column index "${destinationColumnIdx}" out of bounds.`);
    }

    const targetColumn = storage[targetColumnIdx];
    storage.splice(targetColumnIdx, 1);
    storage.splice(destinationColumnIdx, 0, targetColumn);
  }

  selectedColumnOnDrag(e: DragEvent, isPivot: boolean, targetIdx: number) {
    const dataTransferType = getDataTransferType(isPivot);
    if (e.dataTransfer === null) {
      return;
    }
    e.dataTransfer.setData(dataTransferType, targetIdx.toString());
  }

  selectedColumnOnDrop(
      e: DragEvent, isPivot: boolean, destinationColumnIdx: number) {
    const dataTransferType = getDataTransferType(isPivot);

    if (e.dataTransfer === null) {
      return;
    }
    if (!e.dataTransfer.types.includes(dataTransferType)) {
      return;
    }
    const targetColumnIdxString = e.dataTransfer.getData(dataTransferType);
    const targetColumnIdx = Number(targetColumnIdxString);
    if (isNaN(targetColumnIdx)) {
      throw Error(
          `Target column index "${targetColumnIdxString}" is not valid.`);
    }

    this.reorderPivotTableDraggedColumn(
        isPivot, targetColumnIdx, destinationColumnIdx);
    e.dataTransfer.clearData(dataTransferType);
  }

  // Gets column index in availableColumns based on its attributes.
  getColumnIndex(columnAttrs: PivotAttrs|AggregationAttrs) {
    let index = 0;
    for (const {tableName, columns} of this.availableColumns) {
      if (tableName === columnAttrs.tableName) {
        const colIdx =
            columns.findIndex(column => column === columnAttrs.columnName);
        return colIdx === -1 ? -1 : index + colIdx;
      }
      index += columns.length;
    }
    return -1;
  }

  selectPivotTableColumn(columnAttrs: PivotAttrs|AggregationAttrs) {
    if (!isAggregationAttrs(columnAttrs) !== this.isPivot) {
      this.togglePivotSelection();
    }
    const colIndex = this.getColumnIndex(columnAttrs);
    if (colIndex === -1) {
      throw Error(`Selected column "${columnAttrs.tableName} ${
          columnAttrs.columnName}" not found in availableColumns.`);
    }
    this.setSelectedPivotTableColumnIndex(colIndex);

    if (isAggregationAttrs(columnAttrs)) {
      const aggIndex = this.availableAggregations.findIndex(
          aggregation => aggregation === columnAttrs.aggregation);
      if (aggIndex === -1) {
        throw Error(`Selected aggregation "${
            columnAttrs.aggregation}" not found in availableAggregations.`);
      }
      this.setSelectedPivotTableAggregationIndex(aggIndex);
    }
  }

  queryPivotTableChanges() {
    if (this.selectedAggregations === undefined ||
        this.selectedPivots === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not initialized ' +
          'before query request.');
    }
    if (this.pivotTableId === undefined) {
      throw Error('PivotTableId was not initialized before query request.');
    }
    globals.dispatch(Actions.setSelectedPivotsAndAggregations({
      pivotTableId: this.pivotTableId,
      selectedPivots: this.selectedPivots,
      selectedAggregations: this.selectedAggregations
    }));
    globals.dispatch(Actions.setPivotTableRequest(
        {pivotTableId: this.pivotTableId, action: 'QUERY'}));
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
