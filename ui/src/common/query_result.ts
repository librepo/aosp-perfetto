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

// Usage:
// let res : QueryResult = engine.query('select a, b, c from ...');
// let iter : QueryIterator = res.getIterator({'a': NUM, 'b': NUM, 'c': NUM});
// while (iter.next()) {
//   console.log(iter.a, iter.b, iter.c);
// }

import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../base/deferred';
import {assertExists, assertTrue} from '../base/logging';
import {utf8Decode} from '../base/string_utils';

const TAG_LEN_DELIM = 2;

// This has to match CellType in trace_processor.proto.
enum CellType {
  CELL_NULL = 1,
  CELL_VARINT = 2,
  CELL_FLOAT64 = 3,
  CELL_STRING = 4,
  CELL_BLOB = 5,
}

// The is the object returned by the query() method. This class has two
// responsiblities:
// 1. Allow the caller (the code that does the query) to obtain an iterator on
//    the data set and, when the end of a batch is reached, wait asynchronously
//    for new batches.
// 2. Hold onto the raw result data received by the query engine and keep track
//    of the result metadata (column names, errors, eof)
export class QueryResult {
  columnNames: string[] = [];
  error = '';
  allBatchesReceived = false;

  // TODO(primiano): for the moment new batches are appended but old batches
  // are never removed. This won't work with abnormally large result sets, as
  // it will stash all rows in memory. We could switch to a model where the
  // iterator is destructive and deletes batch objects once iterating past the
  // end of each batch. If we do that, than we need to assign monotonic IDs to
  // batches. Also if we do that, we should prevent creating more than one
  // iterator for a QueryResult.
  batches: Uint8Array[] = [];

  // Readers queued in waitNextBatch(), waiting to be awoken when the new
  // batch arrives.
  pendingPromises: Array<Deferred<void>> = [];

  // Called by the client.
  getIterator(): QueryIterator {
    return new QueryIterator(this);
  }

  // Called by the engine when a new QueryResult is available. Note that a
  // single Query() call can yield >1 QueryResult due to result batching
  // if more than ~64K of data are returned, e.g. when returning O(M) rows.
  // Arguments:
  //   resBytes: a proto-encoded trace_processor.QueryResult message.
  appendQueryResult(resBytes: Uint8Array) {
    const reader = protobuf.Reader.create(resBytes);
    assertTrue(reader.pos === 0);
    while (reader.pos < reader.len) {
      const tag = reader.uint32();
      switch (tag >>> 3) {
        case 1:  // column_names
          this.columnNames.push(reader.string());
          break;
        case 2:  // error
          this.error = reader.string();
          break;
        case 3:  // batch
          const batchLen = reader.uint32();
          const batch = resBytes.subarray(reader.pos, reader.pos + batchLen);
          this.batches.push(batch);
          reader.pos += batchLen;
          break;
        default:
          console.warn(`Unexpected QueryResult field ${tag >>> 3}`);
          reader.skipType(tag & 7);
          break;
      }  // switch (tag)
    }    // while (pos < end)

    const promises = this.pendingPromises.splice(0);  // splice(0): std::move().
    for (const promise of promises) {
      promise.resolve();
    }
  }
}

// The iterator object returned by QueryResult.getIterator(). Allows to iterate
// synchronously on a row set as long as there is data into the batch.
// TODO explain JIT optimization and why batching is not transparent.
export class QueryIterator {
  private result: QueryResult;
  private batchIdx = -1;
  private reader?: protobuf.Reader;
  private cellsOff = 0;
  private float64?: Float64Array;
  private float64off = 0;
  private blobs: Uint8Array[] = [];
  private blobOff = 0;
  private stringCells: string[] = [];
  private stringOff = 0;
  private varIntReader?: protobuf.Reader;
  // |cellsEnd| is initialized to -1 so that the very first call to next() hits
  // the tryMoveToNextBatch() branch without requiring an extra branch.
  private cellsEnd = -1;

  // These fields are sparsely populated after each next() col and refer to the
  // data for the current row. They all have |numColumns| length.
  // These are organized as sparse arrays to avoid doing dynamic type lookups
  // in the fastpath.
  private cellType: number[] = [];
  private cellNumericValue: number[] = [];  // For CELL_VARINT and CELL_FLOAT64.
  private cellBlobValue: Uint8Array[] = [];  // For CELL_BLOB.
  private cellStringValue: string[] = [];  // For CELL_BLOB.


  // These fields are cached from the parent QueryResult object to avoid double
  // indirection layers in hot paths.
  private batch?: Uint8Array = undefined;
  private numColumns = 0;  // cached
  private columnNames: string[] = [];
  // A reverse index that allows to map key names into column indexes.
  private columnNamesIndex: {[key: string]: number} = {};


  constructor(result_: QueryResult) {
    this.result = result_;
  }

  tryMoveToNextBatch(): boolean {
    const nextBatchIdx = this.batchIdx + 1;
    if (nextBatchIdx >= this.result.batches.length) {
      return false;
    }
    this.batchIdx = nextBatchIdx;
    this.batch = assertExists(this.result.batches[nextBatchIdx]);
    const reader = protobuf.Reader.create(this.batch);
    this.reader = reader;
    this.columnNames = this.result.columnNames;
    this.columnNamesIndex = {};
    for (let i = 0; i < this.columnNames.length; ++i) {
      this.columnNamesIndex[this.columnNames[i]] = i;
    }
    this.numColumns = this.columnNames.length;
    assertTrue(reader.pos === 0);
    const end = reader.len;
    this.cellsOff = 0;
    this.cellsEnd = -1;
    this.float64 = new Float64Array(0);
    this.float64off = 0;
    this.blobs = [];
    this.blobOff = 0;
    this.stringCells = [];
    this.stringOff = 0;

    while (reader.pos < end) {
      const tag = reader.uint32();
      switch (tag >>> 3) {
        case 1:  // cells, one byte descriptor per cell.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          const cellsLen = reader.uint32();
          this.cellsOff = reader.pos;
          this.cellsEnd = reader.pos + cellsLen;
          this.reader.pos += cellsLen;
          break;

        case 2:  // varint_cells, a packed varint buffer.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          const packLen = reader.uint32();
          const varIntReader = protobuf.Reader.create(reader.buf);
          varIntReader.pos = reader.pos;
          varIntReader.len = packLen;
          this.varIntReader = varIntReader;
          this.reader.pos += packLen;
          break;

        case 3:  // float64_cells, a 64-bit aligned packed fixed64 buffer.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          const f64Len = reader.uint32();
          assertTrue(f64Len % 8 === 0);
          const f64Off = this.batch.byteOffset + reader.pos;
          // When using the production code in trace_processor's rpc.cc, the
          // float64 should be 8-bytes aligned. The slow-path case is only for
          // tests.
          if (f64Off % 8 === 0) {
            this.float64 = new Float64Array(this.batch.buffer, f64Off, f64Len);
          } else {
            const slice = this.batch.buffer.slice(f64Off, f64Off + f64Len);
            this.float64 = new Float64Array(slice);
          }
          this.reader.pos += f64Len;
          break;

        case 4:  // blob_cells: one entry per blob.
          assertTrue((tag & 7) === TAG_LEN_DELIM);
          // protobufjs's bytes() under the hoods calls slice() and creates
          // a copy. Fine here as blobs are rare and not a fastpath.
          this.blobs.push(new Uint8Array(reader.bytes()));
          break;

        case 5:  // string_cells: all the string concatenated with \0s.
          assertTrue((tag & 7) === TAG_LEN_DELIM);
          const strLen = reader.uint32();
          assertTrue(reader.pos + strLen <= end);
          const subArr = this.batch.subarray(reader.pos, reader.pos + strLen);
          assertTrue(subArr.length === strLen);
          this.stringCells = utf8Decode(subArr).split('\0');
          reader.pos += strLen;
          break;

        case 6:  // is_last_batch (boolean).
          if (reader.bool()) {
            this.result.allBatchesReceived = true;
          }
          break;

        default:
          console.warn(`Unexpected QueryResult.CellsBatch field ${tag >>> 3}`);
          reader.skipType(tag & 7);
          break;
      }  // switch(tag)
    }    // while (pos < end)
    return true;
  }

  get eof() {
    return this.result.allBatchesReceived;
  }

  // Moves the cursor next by one row. This must be called before accessing the
  // first row in the result.
  // Returns true if the row is fetched and the iterator can be used,
  //         false if no row is available.
  // When this returns false, two cases are possible:
  // - eof() = true: We reached the end of the result set.
  // - eof() = false: We reached the end of the current batch, but more rows
  //   might come later on. The caller should call waitNextBatch().
  next(): boolean {
    const numColumns = this.numColumns;
    if (this.cellsOff + numColumns > this.cellsEnd) {
      if (!this.tryMoveToNextBatch()) return false;
      // throw new Error('TODO DNS do something here');
    }

    this.cellType = new Array(numColumns).fill(null);
    this.cellBlobValue = new Array(numColumns).fill(null);
    this.cellNumericValue = new Array(numColumns).fill(null);
    this.cellStringValue = new Array(numColumns).fill(null);

    // Read the current row.
    for (let i = 0; i < numColumns; i++) {
      const cellType = this.batch![this.cellsOff++];
      this.cellType[i] = cellType;
      switch (cellType) {
        case CellType.CELL_NULL:
          break;

        case CellType.CELL_VARINT:
          this.cellNumericValue[i] = this.varIntReader!.int32();  // TODO DNS deal with this
          break;

        case CellType.CELL_FLOAT64:
          this.cellNumericValue[i] = this.float64![this.float64off++];
          break;

        case CellType.CELL_STRING:
          this.cellStringValue[i] = this.stringCells[this.stringOff++];
          break;

        case CellType.CELL_BLOB:
          this.cellBlobValue[i] = this.blobs[this.blobOff++];
          break;

        default:
          throw new Error('Invalid cell type');  // TODO DNS future proof?
          break;
      }
    }  // For (cells)
    return true;
  }

  waitNextBatch(): Promise<void> {
    const promise = defer<void>();
    this.result.pendingPromises.push(promise);
    // TODO(primiano): possible race? What if a new batch arrived after the
    // caller saw next() returning false and before calling waitNextBatch().
    // It shouldn't happen if the caller behaves well though.
    return promise;
  }

  getNumOrNull(colName: string) : number|null {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellNumericValue[colIdx];
    return res;
  }

  getNum(colName: string) : number {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellNumericValue[colIdx];
    if (res === null) throw new Error(`Column ${colName} is unexpectedly NULL`);
    return res;
  }

  getStrOrNull(colName: string) : string|null {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellStringValue[colIdx];
    return res;
  }

  getStr(colName: string) : string {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellStringValue[colIdx];
    if (res === null) throw new Error(`Column ${colName} is unexpectedly NULL`);
    return res;
  }

  getBlobOrNull(colName: string) : Uint8Array|null {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellBlobValue[colIdx];
    return res;
  }

  getBlob(colName: string) : Uint8Array {
    const colIdx = assertExists(this.columnNamesIndex[colName]);
    const res = this.cellBlobValue[colIdx];
    if (res === null) throw new Error(`Column ${colName} is unexpectedly NULL`);
    return res;
  }
}
