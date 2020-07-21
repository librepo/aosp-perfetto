// Copyright (C) 2020 The Android Open Source Project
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

import { perfetto } from '../gen/protos';
import ResultProto = perfetto.protos.QueryResult;
import { QueryResult } from './query_result';

test('QueryResultIterator', () => {
  const res = ResultProto.create();
  const blobs = new Uint8Array([0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6]);
  res.columnNames.push('c1');
  res.columnNames.push('c2');
  res.columnNames.push('c3');
  res.columnNames.push('c4');
  res.columnNames.push('c5');

  const batch = ResultProto.CellsBatch.create();
  for (let i = 0; i < 3; i++) {
    batch.cells.push(4 /*CELL_STRING*/);
    batch.cells.push(2 /*CELL_VARINT*/);
    batch.cells.push(3 /*CELL_FLOAT64*/);
    batch.cells.push(1 /*CELL_NULL*/);
    batch.cells.push(5 /*CELL_BLOB*/);
  }
  batch.stringCells = 'a\0b\0c\0';
  batch.varintCells.push(10, 20, 30);
  batch.float64Cells.push(0.1, 0.2, 0.3);
  batch.blobCells.push(blobs.slice(0, 3), blobs.slice(3, 5), blobs.slice(5, 6));
  res.batch.push(batch);
  const fakeResult = ResultProto.encode(res).finish();

  const rr = new QueryResult();
  rr.appendQueryResult(fakeResult);
  const iter = rr.getIterator();
  const rows = [];
  while (iter.next()) {
    rows.push(Object.assign({}, iter.row));
  }
  expect(rows).toEqual([
    { c1: 'a', c2: 10, c3: 0.1, c4: null, c5: blobs.slice(0, 3) },
    { c1: 'b', c2: 20, c3: 0.2, c4: null, c5: blobs.slice(3, 5) },
    { c1: 'c', c2: 30, c3: 0.3, c4: null, c5: blobs.slice(5, 6) },
  ]);
});


// test('QueryResultIterator.multiBatch', () => {
//   const res = ResultProto.create();
//   const blobs = new Uint8Array([0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6]);
//   res.columnNames.push('c1');
//   res.columnNames.push('c2');
//   res.columnNames.push('c3');
//   res.columnNames.push('c4');
//   res.columnNames.push('c5');

//   const batch = ResultProto.CellsBatch.create();
//   res.batch.push(batch);
//   for (let i = 0; i < 3; i++) {
//     batch.cells.push(4 /*CELL_STRING*/);
//     batch.cells.push(2 /*CELL_VARINT*/);
//     batch.cells.push(3 /*CELL_FLOAT64*/);
//     batch.cells.push(1 /*CELL_NULL*/);
//     batch.cells.push(5 /*CELL_BLOB*/);
//   }
//   batch.stringCells = 'a\0b\0c\0';
//   batch.varintCells.push(10, 20, 30);
//   batch.float64Cells.push(0.1, 0.2, 0.3);
//   batch.blobCells.push(blobs.slice(0, 3), blobs.slice(3, 5), blobs.slice(5, 6));
//   const fakeResult = ResultProto.encode(res).finish();

//   const rr = new QueryResult();
//   rr.appendQueryResult(fakeResult);
//   const iter = rr.getIterator();
//   const rows = [];
//   while (iter.next()) {
//     rows.push(Object.assign({}, iter.row));
//   }
//   expect(rows).toEqual([
//     { c1: 'a', c2: 10, c3: 0.1, c4: null, c5: blobs.slice(0, 3) },
//     { c1: 'b', c2: 20, c3: 0.2, c4: null, c5: blobs.slice(3, 5) },
//     { c1: 'c', c2: 30, c3: 0.3, c4: null, c5: blobs.slice(5, 6) },
//   ]);
// });
