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

import {AVAILABLE_AGGREGATIONS, TableAttrs} from '../common/pivot_table_data';
import {PivotTableHelper} from './pivot_table_helper';

const availableColumns: TableAttrs[] =
    [{tableName: 'slice', columns: ['id', 'type', 'dur']}];
const helper = new PivotTableHelper();

function resetHelper() {
  helper.resetPivotTable();
  helper.initializePivotTable(
      'pivotTable', [], [], availableColumns, AVAILABLE_AGGREGATIONS);
}

test('Update selected pivots based on selected indices', () => {
  resetHelper();
  const colIdx = 0;
  helper.setSelectedPivotTableColumnIndex(colIdx);

  helper.updatePivotTableColumnOnSelectedIndex();
  expect(helper.selectedPivots).toEqual([{
    tableName: 'slice',
    columnName: 'id',
  }]);

  helper.updatePivotTableColumnOnSelectedIndex();
  expect(helper.selectedPivots).toEqual([]);
});

test('Update selected aggregations based on selected indices', () => {
  resetHelper();
  helper.togglePivotSelection();
  const colIdx = 2;
  const aggIdx = 1;
  helper.setSelectedPivotTableColumnIndex(colIdx);
  helper.setSelectedPivotTableAggregationIndex(aggIdx);

  helper.updatePivotTableColumnOnSelectedIndex();
  expect(helper.selectedAggregations).toEqual([
    {tableName: 'slice', columnName: 'dur', aggregation: 'SUM', order: 'DESC'}
  ]);

  helper.updatePivotTableColumnOnSelectedIndex();
  expect(helper.selectedAggregations).toEqual([]);
});

test('Change aggregation sorting based on aggregation index', () => {
  resetHelper();
  helper.togglePivotSelection();
  const colIdx = 2;
  const aggIdx = 1;
  helper.setSelectedPivotTableColumnIndex(colIdx);
  helper.setSelectedPivotTableAggregationIndex(aggIdx);
  helper.updatePivotTableColumnOnSelectedIndex();

  const selAggIndex = 0;
  helper.togglePivotTableAggregationSorting(selAggIndex);
  expect(helper.selectedAggregations).toEqual([
    {tableName: 'slice', columnName: 'dur', aggregation: 'SUM', order: 'ASC'}
  ]);
});

test(
    'Changing aggregation sorting with invalid index results in an error',
    () => {
      resetHelper();
      expect(() => helper.togglePivotTableAggregationSorting(1))
          .toThrow('Column index "1" is out of bounds.');
    });

test('Reorder columns based on target and destination indices', () => {
  resetHelper();
  const colIdx1 = 0;
  const colIdx2 = 1;
  helper.setSelectedPivotTableColumnIndex(colIdx1);
  helper.updatePivotTableColumnOnSelectedIndex();
  helper.setSelectedPivotTableColumnIndex(colIdx2);
  helper.updatePivotTableColumnOnSelectedIndex();

  helper.reorderPivotTableDraggedColumn(true, 0, 1);
  expect(helper.selectedPivots).toEqual([
    {tableName: 'slice', columnName: 'type'},
    {tableName: 'slice', columnName: 'id'}
  ]);
});

test('Reordering columns with invalid indices results in an error', () => {
  resetHelper();
  expect(() => helper.reorderPivotTableDraggedColumn(true, 0, 1))
      .toThrow('Target column index "0" out of bounds.');
});

test('Select column based on attributes', () => {
  resetHelper();
  helper.selectPivotTableColumn(
      {tableName: 'slice', columnName: 'dur', aggregation: 'AVG'});
  expect(helper.isPivot).toEqual(false);
  expect(helper.selectedColumnIndex).toEqual(2);
  expect(helper.selectedAggregationIndex).toEqual(2);
});

test('Selecting a column with invalid attributes results in an error', () => {
  resetHelper();
  expect(() => helper.selectPivotTableColumn({
    tableName: 'foo',
    columnName: 'bar',
  })).toThrow('Selected column "foo bar" not found in availableColumns.');
});
