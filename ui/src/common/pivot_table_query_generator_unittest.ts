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

import {PivotTableQueryGenerator} from './pivot_table_query_generator';

interface SelectedColumnsAttrs {
  aggregationFunction: string;
  tableName: string;
  columnName: string;
}

test('Generate query with pivots and aggregations', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedColumns: SelectedColumnsAttrs[] = [];
  selectedColumns.push(
      ...[{aggregationFunction: 'NONE', tableName: 'slice', columnName: 'type'},
          {aggregationFunction: 'NONE', tableName: 'slice', columnName: 'id'},
          {aggregationFunction: 'SUM', tableName: 'slice', columnName: 'dur'}]);
  const expectedQuery =
      'SELECT slice_type,slice_id,SUM_slice_dur_1,SUM_slice_dur_2 FROM (' +
      'SELECT slice_type,slice_id,' +
      'SUM(slice_dur) OVER (PARTITION BY slice_type) AS SUM_slice_dur_1,' +
      'SUM(slice_dur) OVER (PARTITION BY slice_type,slice_id)' +
      ' AS SUM_slice_dur_2 FROM (' +
      'SELECT slice.type AS slice_type,' +
      'slice.id AS slice_id,' +
      'slice.dur AS slice_dur FROM slice WHERE slice.dur != -1))' +
      ' GROUP BY 1,2,3';
  expect(pivotTableQueryGenerator.generateQuery(selectedColumns))
      .toEqual(expectedQuery);
});

test('Generate query with pivots', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedColumns: SelectedColumnsAttrs[] = [];
  selectedColumns.push(
      ...[{aggregationFunction: 'NONE', tableName: 'slice', columnName: 'type'},
          {aggregationFunction: 'NONE', tableName: 'slice', columnName: 'id'}]);
  const expectedQuery = 'SELECT slice_type,slice_id FROM (' +
      'SELECT slice.type AS slice_type,' +
      'slice.id AS slice_id FROM slice WHERE slice.dur != -1) GROUP BY 1,2';
  expect(pivotTableQueryGenerator.generateQuery(selectedColumns))
      .toEqual(expectedQuery);
});

test('Generate query with aggregations', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedColumns: SelectedColumnsAttrs[] = [];
  selectedColumns.push(
      ...[{aggregationFunction: 'SUM', tableName: 'slice', columnName: 'dur'},
          {aggregationFunction: 'MAX', tableName: 'slice', columnName: 'dur'}]);
  const expectedQuery = 'SELECT SUM_slice_dur,MAX_slice_dur FROM (' +
      'SELECT SUM(slice_dur) AS SUM_slice_dur,' +
      'MAX(slice_dur) AS MAX_slice_dur FROM (' +
      'SELECT slice.dur AS slice_dur,slice.dur AS slice_dur FROM' +
      ' slice WHERE slice.dur != -1)) GROUP BY 1,2';
  expect(pivotTableQueryGenerator.generateQuery(selectedColumns))
      .toEqual(expectedQuery);
});