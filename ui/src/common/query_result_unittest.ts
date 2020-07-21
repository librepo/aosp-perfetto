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

import {perfetto} from '../gen/protos';
import ResultProto = perfetto.protos.QueryResult;
import {QueryResult} from './query_result';

test('QueryResultIterator', () => {
  const blobs = new Uint8Array([0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6]);
  const kNumBatches = 3;
  const qr = new QueryResult();
  for (let batchIdx = 0; batchIdx < kNumBatches; batchIdx++) {
    const res = ResultProto.create();
    // Write the column names only on the first batch.
    if (batchIdx === 0) {
      res.columnNames.push('c1');
      res.columnNames.push('c2');
      res.columnNames.push('c3');
      res.columnNames.push('c4');
      res.columnNames.push('c5');
    }

    const batch = ResultProto.CellsBatch.create();
    for (let i = 0; i < 3; i++) {
      batch.cells.push(4 /*CELL_STRING*/);
      batch.cells.push(2 /*CELL_VARINT*/);
      batch.cells.push(3 /*CELL_FLOAT64*/);
      batch.cells.push(1 /*CELL_NULL*/);
      batch.cells.push(5 /*CELL_BLOB*/);
    }
    batch.stringCells = 'a\0b\0c\0';
    batch.varintCells.push(10 + batchIdx, 20 + batchIdx, 30 + batchIdx);
    batch.float64Cells.push(0.1 + batchIdx, 0.2 + batchIdx, 0.3 + batchIdx);
    batch.blobCells.push(
        blobs.slice(0, 3), blobs.slice(3, 5), blobs.slice(5, 6));
    batch.isLastBatch = batchIdx === kNumBatches - 1;
    res.batch.push(batch);
    const resultProto = ResultProto.encode(res).finish();
    qr.appendQueryResult(resultProto);
  }  // for (batchIdx)

  const iter = qr.getIterator();
  const rows = [];
  while (iter.next()) {
    rows.push(Object.assign({}, iter.row));
  }
  expect(iter.eof).toEqual(true);
  expect(qr.allBatchesReceived).toEqual(true);

  expect(rows).toEqual([
    {c1: 'a', c2: 10, c3: 0.1, c4: null, c5: blobs.slice(0, 3)},
    {c1: 'b', c2: 20, c3: 0.2, c4: null, c5: blobs.slice(3, 5)},
    {c1: 'c', c2: 30, c3: 0.3, c4: null, c5: blobs.slice(5, 6)},
    {c1: 'a', c2: 11, c3: 1.1, c4: null, c5: blobs.slice(0, 3)},
    {c1: 'b', c2: 21, c3: 1.2, c4: null, c5: blobs.slice(3, 5)},
    {c1: 'c', c2: 31, c3: 1.3, c4: null, c5: blobs.slice(5, 6)},
    {c1: 'a', c2: 12, c3: 2.1, c4: null, c5: blobs.slice(0, 3)},
    {c1: 'b', c2: 22, c3: 2.2, c4: null, c5: blobs.slice(3, 5)},
    {c1: 'c', c2: 32, c3: 2.3, c4: null, c5: blobs.slice(5, 6)},
  ]);
});



test('QueryResultIterator.waitAsync', async () => {
  const makeBatch = (idx: number, isLastBatch: boolean) => {
    const res = ResultProto.create();
    // Write the column names only on the first batch.
    if (idx === 0) {
      res.columnNames.push('c1');
      res.columnNames.push('c2');
    }
    const batch = ResultProto.CellsBatch.create();
    for (let i = 0; i < 2 * 2; i++) {
      batch.cells.push(2 /*CELL_VARINT*/);
    }
    batch.varintCells.push(10 + idx, 20 + idx, 30 + idx, 40 + idx);
    batch.isLastBatch = isLastBatch;
    res.batch.push(batch);
    return ResultProto.encode(res).finish();
  };

  const qr = new QueryResult();
  const iter = qr.getIterator();

  expect(iter.next()).toEqual(false);
  expect(iter.eof).toEqual(false);

  // Schedule the push of future batches.
  setTimeout(() => qr.appendQueryResult(makeBatch(0, false)), 10);
  setTimeout(() => qr.appendQueryResult(makeBatch(1, false)), 50);
  setTimeout(() => qr.appendQueryResult(makeBatch(2, true)), 100);

  const rows = [];
  for (;;) {
    while (iter.next()) {
      rows.push(Object.assign({}, iter.row));
    }
    if (iter.eof) break;
    await iter.waitNextBatch();
  }

  expect(rows).toEqual([
    {c1: 10, c2: 20},
    {c1: 30, c2: 40},
    {c1: 11, c2: 21},
    {c1: 31, c2: 41},
    {c1: 12, c2: 22},
    {c1: 32, c2: 42},
  ]);
});
