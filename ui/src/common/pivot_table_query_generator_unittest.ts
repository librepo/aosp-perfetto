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
  PivotAttrs,
  SLICE_STACK_COLUMN,
  WHERE_FILTERS,
} from './pivot_table_data';
import {PivotTableQueryGenerator} from './pivot_table_query_generator';

const STACK_QUERY = true;
const NON_STACK_QUERY = false;
const SLICE_TABLE = 'slice';
const STACK_DESCENDANTS_TABLE = 'descendant_slice_by_stack(stack_id) AS slice';

test('Generate query with pivots and aggregations', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedPivots: PivotAttrs[] = [
    {tableName: 'process', columnName: 'name', isStackPivot: false},
    {tableName: 'thread', columnName: 'name', isStackPivot: false},
    {tableName: 'slice', columnName: 'name', isStackPivot: false}
  ];
  const selectedAggregations: AggregationAttrs[] = [
    {aggregation: 'SUM', tableName: 'slice', columnName: 'dur', order: 'DESC'}
  ];
  const expectedQuery = '\nSELECT\n' +
      '"process name",\n' +
      '  "thread name",\n' +
      '  "slice name",\n' +
      '  "slice dur (SUM)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      '"process name",\n' +
      '  "thread name",\n' +
      '  "slice name",\n' +
      '  SUM("slice dur (SUM)") OVER (PARTITION BY "process name",  ' +
      '"thread name",  "slice name") AS "slice dur (SUM)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'process.name AS "process name",\n' +
      '  thread.name AS "thread name",\n' +
      '  slice.name AS "slice name",\n' +
      '  slice.dur AS "slice dur (SUM)"\n' +
      'FROM\n' +
      '(\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') LEFT JOIN (\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.dur != -1\n' +
      'UNION ALL\n' +
      'SELECT\n' +
      'process.name AS "process name",\n' +
      '  thread.name AS "thread name",\n' +
      '  slice.name AS "slice name",\n' +
      '  slice.dur AS "slice dur (SUM)"\n' +
      'FROM\n' +
      '(\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') LEFT JOIN (\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.id IS NULL\n' +
      ')\n' +
      ')\n' +
      'GROUP BY "process name",  "thread name",  "slice name",  ' +
      '"slice dur (SUM)"\n' +
      'ORDER BY "slice dur (SUM)" DESC\n';

  expect(pivotTableQueryGenerator.generateQuery(
             selectedPivots,
             selectedAggregations,
             WHERE_FILTERS,
             SLICE_TABLE,
             NON_STACK_QUERY))
      .toEqual(expectedQuery);
});

test('Generate query with pivots', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedPivots: PivotAttrs[] = [
    {tableName: 'slice', columnName: 'type', isStackPivot: false},
    {tableName: 'slice', columnName: 'id', isStackPivot: false}
  ];
  const selectedAggregations: AggregationAttrs[] = [];
  const expectedQuery = '\nSELECT\n' +
      '"slice type",\n' +
      '  "slice id"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'slice.type AS "slice type",\n' +
      '  slice.id AS "slice id"\n' +
      'FROM\n' +
      '(\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') LEFT JOIN (\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.dur != -1\n' +
      'UNION ALL\n' +
      'SELECT\n' +
      'slice.type AS "slice type",\n' +
      '  slice.id AS "slice id"\n' +
      'FROM\n' +
      '(\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') LEFT JOIN (\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.id IS NULL\n' +
      ')\n' +
      'GROUP BY "slice type",  "slice id"\n';
  expect(pivotTableQueryGenerator.generateQuery(
             selectedPivots,
             selectedAggregations,
             WHERE_FILTERS,
             SLICE_TABLE,
             NON_STACK_QUERY))
      .toEqual(expectedQuery);
});

test('Generate query with aggregations', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedPivots: PivotAttrs[] = [];
  const selectedAggregations: AggregationAttrs[] = [
    {aggregation: 'SUM', tableName: 'slice', columnName: 'dur', order: 'DESC'},
    {aggregation: 'MAX', tableName: 'slice', columnName: 'dur', order: 'ASC'}
  ];
  const expectedQuery = '\nSELECT\n' +
      '"slice dur (SUM)",\n' +
      '  "slice dur (MAX)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'SUM("slice dur (SUM)") AS "slice dur (SUM)",\n' +
      '  MAX("slice dur (MAX)") AS "slice dur (MAX)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'slice.dur AS "slice dur (SUM)",\n' +
      '  slice.dur AS "slice dur (MAX)"\n' +
      'FROM\n' +
      '(\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') LEFT JOIN (\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.dur != -1\n' +
      'UNION ALL\n' +
      'SELECT\n' +
      'slice.dur AS "slice dur (SUM)",\n' +
      '  slice.dur AS "slice dur (MAX)"\n' +
      'FROM\n' +
      '(\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') LEFT JOIN (\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.id IS NULL\n' +
      ')\n' +
      ')\n' +
      'GROUP BY "slice dur (SUM)",  "slice dur (MAX)"\n' +
      'ORDER BY "slice dur (SUM)" DESC,  "slice dur (MAX)" ASC\n';
  expect(pivotTableQueryGenerator.generateQuery(
             selectedPivots,
             selectedAggregations,
             WHERE_FILTERS,
             SLICE_TABLE,
             NON_STACK_QUERY))
      .toEqual(expectedQuery);
});

test('Generate a query with stack pivot', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedPivots: PivotAttrs[] = [
    {tableName: 'slice', columnName: SLICE_STACK_COLUMN, isStackPivot: true},
  ];
  const selectedAggregations: AggregationAttrs[] = [];
  const expectedQuery = '\nSELECT\n' +
      '"slice name (stack)",\n' +
      '  "slice name (hidden)",\n' +
      '  "slice depth (hidden)",\n' +
      '  "slice stack_id (hidden)",\n' +
      '  "slice parent_stack_id (hidden)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'slice.name AS "slice name (stack)",\n' +
      '  slice.name AS "slice name (hidden)",\n' +
      '  slice.depth AS "slice depth (hidden)",\n' +
      '  slice.stack_id AS "slice stack_id (hidden)",\n' +
      '  slice.parent_stack_id AS "slice parent_stack_id (hidden)"\n' +
      'FROM\n' +
      '(\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') LEFT JOIN (\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.dur != -1\n' +
      'UNION ALL\n' +
      'SELECT\n' +
      'slice.name AS "slice name (stack)",\n' +
      '  slice.name AS "slice name (hidden)",\n' +
      '  slice.depth AS "slice depth (hidden)",\n' +
      '  slice.stack_id AS "slice stack_id (hidden)",\n' +
      '  slice.parent_stack_id AS "slice parent_stack_id (hidden)"\n' +
      'FROM\n' +
      '(\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') LEFT JOIN (\n' +
      'slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.id IS NULL\n' +
      ')\n' +
      'GROUP BY "slice name (stack)",  "slice name (hidden)",  ' +
      '"slice depth (hidden)",  "slice stack_id (hidden)",  ' +
      '"slice parent_stack_id (hidden)"\n';
  expect(pivotTableQueryGenerator.generateQuery(
             selectedPivots,
             selectedAggregations,
             WHERE_FILTERS,
             SLICE_TABLE,
             NON_STACK_QUERY))
      .toEqual(expectedQuery);
});

test('Generate a descendant stack query', () => {
  const pivotTableQueryGenerator = new PivotTableQueryGenerator();
  const selectedPivots: PivotAttrs[] = [
    {tableName: 'slice', columnName: SLICE_STACK_COLUMN, isStackPivot: true},
  ];
  const selectedAggregations: AggregationAttrs[] = [];
  const expectedQuery = '\nSELECT\n' +
      '"slice name (stack)",\n' +
      '  "slice name (hidden)",\n' +
      '  "slice depth (hidden)",\n' +
      '  "slice stack_id (hidden)",\n' +
      '  "slice parent_stack_id (hidden)"\n' +
      'FROM (\n' +
      'SELECT\n' +
      'slice.name AS "slice name (stack)",\n' +
      '  slice.name AS "slice name (hidden)",\n' +
      '  slice.depth AS "slice depth (hidden)",\n' +
      '  slice.stack_id AS "slice stack_id (hidden)",\n' +
      '  slice.parent_stack_id AS "slice parent_stack_id (hidden)"\n' +
      'FROM\n' +
      '(\n' +
      'descendant_slice_by_stack(stack_id) AS slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') LEFT JOIN (\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.dur != -1\n' +
      'UNION ALL\n' +
      'SELECT\n' +
      'slice.name AS "slice name (stack)",\n' +
      '  slice.name AS "slice name (hidden)",\n' +
      '  slice.depth AS "slice depth (hidden)",\n' +
      '  slice.stack_id AS "slice stack_id (hidden)",\n' +
      '  slice.parent_stack_id AS "slice parent_stack_id (hidden)"\n' +
      'FROM\n' +
      '(\n' +
      '(\n' +
      'SELECT\n' +
      'track.id,\n' +
      '  process_track.upid,\n' +
      '  thread_track.utid\n' +
      'FROM\n' +
      'track LEFT JOIN\n' +
      '  thread_track ON thread_track.id = track.id LEFT JOIN\n' +
      '  process_track ON track.id = process_track.id\n' +
      ') AS tracks LEFT JOIN (\n' +
      'process LEFT JOIN\n' +
      '  thread ON process.upid = thread.upid\n' +
      ') ON thread.utid = tracks.utid\n' +
      ') LEFT JOIN (\n' +
      'descendant_slice_by_stack(stack_id) AS slice LEFT JOIN\n' +
      '  thread_slice ON slice.id = thread_slice.id\n' +
      ') ON tracks.id = slice.track_id\n' +
      'WHERE\n' +
      'slice.id IS NULL\n' +
      ')\n' +
      'GROUP BY "slice name (stack)",  "slice name (hidden)",  ' +
      '"slice depth (hidden)",  "slice stack_id (hidden)",  ' +
      '"slice parent_stack_id (hidden)"\n' +
      'ORDER BY "slice depth (hidden)" ASC\n';

  expect(pivotTableQueryGenerator.generateQuery(
             selectedPivots,
             selectedAggregations,
             WHERE_FILTERS,
             STACK_DESCENDANTS_TABLE,
             STACK_QUERY))
      .toEqual(expectedQuery);
});
