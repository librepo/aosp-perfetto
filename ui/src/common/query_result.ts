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

// TODO(primiano) change RPC and make sure that it will return whole rows and
// not stop to 1/3 cells of last row. DNS.

import {read as utf8Read} from '@protobufjs/utf8';
import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../base/deferred';
import {assertExists, assertTrue} from '../base/logging';

const TAG_LEN_DELIM = 2;

// TextDecoder requires the full DOM and isn't available in tests.
const decoderForTests = {
  decode: (buf: Uint8Array) => utf8Read(buf, 0, buf.length)
};
let UTF8Decoder: {decode: (buf: Uint8Array) => string;};
try {
  UTF8Decoder = new TextDecoder('utf-8');
} catch (_) {
  UTF8Decoder = decoderForTests;
}

// The is the object returned by the query() method. This class has two
// responsiblities:
// 1. Hold onto the raw result data received by the query engine and keep track
//    of the result metadata (column names, errors, eof)
// 2. Allow the caller to obtain an iterator on the data set and, when the end
//    of a batch is reached, wait asynchronously for new batches.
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

    const promises = this.pendingPromises.splice(0);  // std::move() in essence.
    for (const promise of promises) {
      promise.resolve();
    }
  }
}

// The iterator object returned by QueryResult.getIterator(). Allows to iterate
// synchronously on a row set as long as there is data into the batch.
// At the end of the iteration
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

  row: {[key: string]: null|string|number|Uint8Array} = {};

  // These fields are cached from the parent QueryResult object to avoid double
  // indirection layers in hot paths.
  private batch?: Uint8Array = undefined;
  private numColumns = 0;  // cached
  private columnNames: string[] = [];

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
    this.numColumns = this.columnNames.length;
    this.row = {};
    for (const key of this.columnNames) this.row[key] = null;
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
          this.stringCells = UTF8Decoder.decode(subArr).split('\0');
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
  //   might come later on.
  next(): boolean {
    if (this.cellsOff + this.numColumns > this.cellsEnd) {
      if (!this.tryMoveToNextBatch()) return false;
      // throw new Error('TODO DNS do something here');
    }

    // Read the current row.
    for (let i = 0; i < this.numColumns; i++) {
      const colName = this.columnNames[i];
      const cellType = this.batch![this.cellsOff++];
      switch (cellType) {
        case 1:  // CELL_NULL
          this.row[colName] = null;
          break;

        case 2:  // CELL_VARINT
          this.row[colName] =
              this.varIntReader!.int32();  // TODO DNS deal with this
          break;

        case 3:  // CELL_FLOAT64
          this.row[colName] = this.float64![this.float64off++];
          break;

        case 4:  // CELL_STRING
          this.row[colName] = this.stringCells[this.stringOff++];
          break;

        case 5:  // CELL_BLOB
          this.row[colName] = this.blobs[this.blobOff++];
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
}
