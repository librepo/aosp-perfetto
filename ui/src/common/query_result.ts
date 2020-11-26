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

import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../base/deferred';
import {assertExists, assertFalse, assertTrue} from '../base/logging';
import { Row, RowIterator } from './query_iterator';
import {utf8Decode} from '../base/string_utils';

// TODO error handling on this.error.
// TODO check that returned columns are consistent with the expected keys.

// This has to match CellType in trace_processor.proto.
enum CellType {
  CELL_NULL = 1,
  CELL_VARINT = 2,
  CELL_FLOAT64 = 3,
  CELL_STRING = 4,
  CELL_BLOB = 5,
}

const TAG_LEN_DELIM = 2;

// This is the interface exposed to readers (e.g. tracks). The underlying object
// (QueryResultImpl) owns the result data. This allows to obtain iterators on
// that. In future it will allow to wait for incremental updates (new rows being
// fetched) for streaming queries.
export interface QueryResult {
  // Obtains an iterator.
  // TODO(primiano): this should have an option to destruct data as we read. In
  // the case of a long query (e.g. SELECT * FROM sched in the query prompt)
  // we don't want to accumulate everything in memory. OTOH UI tracks want to
  // keep the data around so they can redraw them on each animation frame. For
  // now we keep everything in memory in the QueryResultImpl object.
  iter<T extends Row>(spec: T): RowIterator<T>;

  // Returns a promise that is resolved only when all rows (i.e. all batches)
  // have been fetched. The promise return value is always the object iself.
  waitAllRows(): Promise<QueryResult>;

  // If != undefined the query errored out and error() contains the message.
  error() : string | undefined;

  // Returns the number of rows accumulated so far. Note that this number can
  // change over time as more batches are received. It becomes stable only
  // when isComplete() returns true or after waitAllRows() is resolved.
  numRows() : number;

  // If true all rows have been fetched. Calling iter() will iterate through the
  // last row. If false, iter() will return an iterator which might iterate
  // through some rows (or none) but will surely not reach the end.
  isComplete(): boolean;
}

// Interface exposed to the two Engine implementations (Wasm and RPC) to pump
// in the data as new row batches are available.
export interface WritableQueryResult {
  // This is called by the engine implementation when a new result batch (i.e.
  // a block of rows) is available. |resBytes| is a proto-encoded
  // trace_processor.QueryResult message.
  //  The overall flow looks as follows:
  // - The user calls engine.queryV2('select ...') and gets a QueryResult back.
  // - The query call posts a message to the worker that runs the SQL engine (
  //   or sends a HTTP request in case of the RPC+HTTP interface).
  // - The returned QueryResult object is initially empty.
  // - Over time, the sql engine will postMessage() back results in batches.
  // - Each bach will end up calling this appendResultBatch() method.
  // - If there is any pending promise (e.g. the caller called
  //   queryResult.waitAllRows()), this call will awake them (if this is the
  //   last batch).
  appendResultBatch(resBytes: Uint8Array) : void;
}

class QueryResultImpl implements QueryResult, WritableQueryResult {
  columnNames: string[] = [];
  private _columnNamesReceived = false;
  private _error ?: string;
  private _numRows = 0;
  private _allBatchesReceived = false;

  // --- QueryResult implementation.

  // TODO(primiano): for the moment new batches are appended but old batches
  // are never removed. This won't work with abnormally large result sets, as
  // it will stash all rows in memory. We could switch to a model where the
  // iterator is destructive and deletes batch objects once iterating past the
  // end of each batch. If we do that, than we need to assign monotonic IDs to
  // batches. Also if we do that, we should prevent creating more than one
  // iterator for a QueryResult.
  batches: ResultBatch[] = [];

  // Readers queued in waitNextBatch(), waiting to be awoken when the new
  // batch arrives.
  private pendingPromises: Array<Deferred<QueryResult>> = [];

  // Promise awaiting on waitAllRows(). This should be resolved only when the
  // last result batch has been been retrieved.
  private allRowsPromise ?: Deferred<QueryResult>;

  iter<T extends Row>(spec: T): RowIterator<T> {
    return new ResultIterator(spec, this);
  }

  isComplete(): boolean { return this._allBatchesReceived; }

  numRows() : number { return this._numRows; }

  error() : string | undefined {
    return this._error;
  }

  // Can be called only once.
  waitAllRows(): Promise<QueryResult> {
    assertTrue(this.allRowsPromise === undefined);
    this.allRowsPromise = defer<QueryResult>();
    if (this._allBatchesReceived) {
      this.resolveOrReject(this.allRowsPromise, this);
    }
    return this.allRowsPromise;
  }

  // --- WritableQueryResult implementation.

  // Called by the engine when a new QueryResult is available. Note that a
  // single Query() call can yield >1 QueryResult due to result batching
  // if more than ~64K of data are returned, e.g. when returning O(M) rows.
  // Arguments:
  //   resBytes: a proto-encoded trace_processor.QueryResult message.
  appendResultBatch(resBytes: Uint8Array) {
    const reader = protobuf.Reader.create(resBytes);
    assertTrue(reader.pos === 0);
    while (reader.pos < reader.len) {
      const tag = reader.uint32();
      switch (tag >>> 3) {
        case 1:  // column_names
          this.columnNames.push(reader.string());
          this._columnNamesReceived = true;
          break;
        case 2:  // error
          // The query has errored only if the |error| field is non-empty.
          // We don't distinguish in proto between non-present and empty.
          // Make sure we don't propagate ambiguous empty strings around in JS.
          const err = reader.string();
          this._error = (err !== undefined && err.length) ? err : undefined;
          break;
        case 3:  // batch
          const batchLen = reader.uint32();
          const batchRaw = resBytes.subarray(reader.pos, reader.pos + batchLen);
          reader.pos += batchLen;
          const parsedBatch = new ResultBatch(batchRaw);
          this.batches.push(parsedBatch);
          this._allBatchesReceived = parsedBatch.allBatchesReceived;
          // In theory one could construct a valid proto pushing the column
          // names at the end. In practice the QueryResultSerializer doesn't do
          // that so it's not worth complicating the code. Just adding a check
          // to fail fast if that happens. Note that numColumns == 0 is still
          // plausible for queries like 'CREATE TABLE';
          assertTrue(this._columnNamesReceived);
          const numColumns = this.columnNames.length;
          if (numColumns !== 0) {
            assertTrue(parsedBatch.numCells % numColumns === 0);
            this._numRows += parsedBatch.numCells / numColumns;
          }
          break;
        default:
          console.warn(`Unexpected QueryResult field ${tag >>> 3}`);
          reader.skipType(tag & 7);
          break;
      }  // switch (tag)
    }    // while (pos < end)

    const promises = this.pendingPromises.splice(0);  // splice(0): std::move().
    for (const promise of promises) {
      this.resolveOrReject(promise, this);
    }

    if (this.allBatchesReceived && this.allRowsPromise !== undefined) {
      this.resolveOrReject(this.allRowsPromise, this);
    }
  }

  ensureAllRowsPromise() : Promise<QueryResult> {
    if (this.allRowsPromise === undefined) {
      this.waitAllRows();  // Will populate |this.allRowsPromise|.
    }
   return assertExists(this.allRowsPromise);
  }

  private resolveOrReject(promise: Deferred<QueryResult>, arg: QueryResult) {
    if (this._error === undefined) {
      promise.resolve(arg);
    } else {
      promise.reject(new Error(this._error));
    }
  }
}

// TODO comment that this does only half decoding, only identifies offsets.
class ResultBatch {
  readonly allBatchesReceived : boolean = false;
  readonly rawData: Uint8Array;
  readonly cellTypesOff : number = 0;
  readonly cellTypesLen : number = 0;
  readonly varintOff : number = 0;
  readonly varintLen : number = 0;
  readonly float64Cells = new Float64Array();
  readonly blobCells: Uint8Array[] = [];
  readonly stringCells: string[] = [];

  constructor (rawData: Uint8Array) {
    this.rawData = rawData;
    const rawBatch = this.rawData;
    const reader = protobuf.Reader.create(rawBatch);
    assertTrue(reader.pos === 0);
    const end = reader.len;

    while (reader.pos < end) {
      const tag = reader.uint32();
      switch (tag >>> 3) {
        case 1:  // cells, one byte descriptor per cell.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          this.cellTypesLen = reader.uint32();
          this.cellTypesOff = reader.pos;
          reader.pos += this.cellTypesLen;
          break;

        case 2:  // varint_cells, a packed varint buffer.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          const packLen = reader.uint32();
          this.varintOff = reader.pos;
          this.varintLen = packLen;
          assertTrue(reader.buf === rawData);
          assertTrue(this.varintOff + this.varintLen <= rawData.byteOffset + rawData.byteLength);
          reader.pos += packLen;
          break;

        case 3:  // float64_cells, a 64-bit aligned packed fixed64 buffer.
          assertTrue((tag & 7) === TAG_LEN_DELIM);  // Must be packed varint.
          const f64Len = reader.uint32();
          assertTrue(f64Len % 8 === 0);
          // JS specs are funny, Float64Array takes offset in bytes but the
          // length in words.
          const f64Words = f64Len / 8;
          const f64Off = rawBatch.byteOffset + reader.pos;
          // When using the production code in trace_processor's rpc.cc, the
          // float64 should be 8-bytes aligned. The slow-path case is only for
          // tests.
          if (f64Off % 8 === 0) {
            this.float64Cells = new Float64Array(rawBatch.buffer, f64Off, f64Words);
          } else {
            const slice = rawBatch.buffer.slice(f64Off, f64Off + f64Words);
            this.float64Cells = new Float64Array(slice);
          }
          reader.pos += f64Len;
          break;

        case 4:  // blob_cells: one entry per blob.
          assertTrue((tag & 7) === TAG_LEN_DELIM);
          // protobufjs's bytes() under the hoods calls slice() and creates
          // a copy. Fine here as blobs are rare and not a fastpath.
          this.blobCells.push(new Uint8Array(reader.bytes()));
          break;

        case 5:  // string_cells: all the string concatenated with \0s.
          assertTrue((tag & 7) === TAG_LEN_DELIM);
          const strLen = reader.uint32();
          assertTrue(reader.pos + strLen <= end);
          const subArr = rawBatch.subarray(reader.pos, reader.pos + strLen);
          assertTrue(subArr.length === strLen);
          this.stringCells = utf8Decode(subArr).split('\0');
          reader.pos += strLen;
          break;

        case 6:  // is_last_batch (boolean).
          if (reader.bool()) {
            this.allBatchesReceived = true;
          }
          break;

        case 7:  // padding for realignment;
          reader.skipType(tag & 7);
          break;

        default:
          console.warn(`Unexpected QueryResult.CellsBatch field ${tag >>> 3}`);
          reader.skipType(tag & 7);
          break;
      }  // switch(tag)
    }    // while (pos < end)
  }

  get numCells() { return this.cellTypesLen; }
}

class ResultIterator<T extends Row> implements RowIterator<T> {
  row: T;  // TODO explain this is the result object.

  // The QueryResult object we are reading data from. The engine will pump
  // batches over time into this object.
  private result: QueryResultImpl;

  // The batch index within |result.batches| we are currently iterating on.
  // This changes only when next() hits the end of the current batch and moves
  // on with tryMoveToNextBatch().
  private batchIdx = -1;

  // All the member variables in the group below point to the identically-named
  // members in result.batch[batchIdx]. This is to avoid indirection layers in
  // the next() hotpath, so we can do this.float64Cells vs
  // this.result.batch[this.batchIdx].float64Cells.
  private rawBatch: Uint8Array = new Uint8Array();
  private columnNames: string[] = [];
  private numColumns = 0;
  private cellTypesEnd = -1; // -1 so the 1st next() hits tryMoveToNextBatch().
  private float64Cells: Float64Array = new Float64Array();
  private varIntReader: protobuf.Reader = protobuf.Reader.create(this.rawBatch);
  private blobCells: Uint8Array[] = [];
  private stringCells: string[] = [];

  // These members instead are incremented as we read cells from next(). They
  // are the mutable state of the iterator.
  private nextCellTypeOff = 0;
  private nextFloat64Cell = 0;
  private nextStringCell = 0;
  private nextBlobCell = 0;
  private isValid = false;

  constructor(querySpec: T, res: QueryResultImpl) {
    this.row = {...querySpec};  // ... -> Copy all the key/value pairs.
    this.result = res;
    this.next();
  }

  // TODO check this. What is the real semantic?
  valid(): boolean { return this.isValid; }

  // Moves the cursor next by one row. This must be called before accessing the
  // first row in the result.
  // Returns true if the row is fetched and the iterator can be used,
  //         false if no row is available.
  // When this returns false, two cases are possible:
  // - eof() = true: We reached the end of the result set.
  // - eof() = false: We reached the end of the current batch, but more rows
  //   might come later on. The caller should call waitNextBatch().
  next() {
    // At some point we might reach the end of the current batch, but the next
    // batch might be available, without async awaits. In this case we want
    // next() to transparently move on to the next batch.
    while (this.nextCellTypeOff + this.numColumns > this.cellTypesEnd) {
      // If TraceProcessor is behaving well, we should never end up in a
      // situation where we have leftover cells. TP is expected to serialize
      // whole rows in each QueryResult batch and NOT truncate them midway.
      // If this assert fires the TP RPC logic has a bug.
      assertTrue(this.nextCellTypeOff === this.cellTypesEnd || this.cellTypesEnd === -1);
      if (!this.tryMoveToNextBatch()) {
        this.isValid = false;
        return;
      }
    }

    // See https://github.com/microsoft/TypeScript/issues/31661 for why we
    // need the "as Row" here.
    const curRow = this.row as Row;
    const numColumns = this.numColumns;

    // Read the current row.
    for (let i = 0; i < numColumns; i++) {
      const cellType = this.rawBatch![this.nextCellTypeOff++];
      const colName = this.columnNames[i];

      switch (cellType) {
        case CellType.CELL_NULL:
          curRow[colName] = null;
          break;

        case CellType.CELL_VARINT:
          const val = this.varIntReader!.int64();
          // This is very subtle. Long.js support is really disabled, so int64
          // returns a number, not a Long struct (the TS interface seems out of
          // sync).
          assertTrue(typeof val === 'number');
          curRow[colName] = val as {} as number;
          break;

        case CellType.CELL_FLOAT64:
          curRow[colName] = this.float64Cells![this.nextFloat64Cell++];
          break;

        case CellType.CELL_STRING:
          curRow[colName] = this.stringCells[this.nextStringCell++];
          break;

        case CellType.CELL_BLOB:
          const blob = this.blobCells[this.nextBlobCell++];
          throw new Error(`TODO implement BLOB support (${blob})`);
          // outRow[colName] = blob;
          break;

        default:
          throw new Error('Invalid cell type');  // TODO DNS future proof?
      }
    }  // For (cells)
    this.isValid = true;
  }

  private tryMoveToNextBatch(): boolean {
    const nextBatchIdx = this.batchIdx + 1;
    if (nextBatchIdx >= this.result.batches.length) {
      return false;
    }
    this.columnNames = this.result.columnNames;
    this.numColumns = this.columnNames.length;

    this.batchIdx = nextBatchIdx;
    const batch = assertExists(this.result.batches[nextBatchIdx]);
    this.rawBatch = batch.rawData;
    this.nextCellTypeOff = batch.cellTypesOff;
    this.cellTypesEnd = batch.cellTypesOff + batch.cellTypesLen;
    this.float64Cells = batch.float64Cells;
    this.blobCells = batch.blobCells;
    this.stringCells = batch.stringCells;
    this.varIntReader = protobuf.Reader.create(batch.rawData);
    this.varIntReader.pos = batch.varintOff;
    this.varIntReader.len = batch.varintOff + batch.varintLen;
    this.nextFloat64Cell = 0;
    this.nextStringCell = 0;
    this.nextBlobCell = 0;
    return true;
  }
}

class WaitableQueryResultImpl implements QueryResult, WritableQueryResult, PromiseLike<QueryResult> {
  private impl = new QueryResultImpl();
  private thenCalled = false;

  // QueryResult implementation. Proxies all calls to the impl object.
  iter<T extends Row>(spec: T) { return this.impl.iter(spec); }
  waitAllRows() { return this.impl.waitAllRows(); }
  isComplete() { return this.impl.isComplete(); }
  numRows() { return this.impl.numRows(); }
  error() { return this.impl.error(); }

  // WritableQueryResult implementation.
  appendResultBatch(resBytes: Uint8Array) { return this.impl.appendResultBatch(resBytes); }

  // PromiseLike<QueryResult> implementaton.

  // tslint:disable-next-line no-any
  then(onfulfilled: any, onrejected: any) : any {
    assertFalse(this.thenCalled);
    this.thenCalled = true;
    return this.impl.ensureAllRowsPromise().then(onfulfilled, onrejected);
  }

  // tslint:disable-next-line no-any
  catch(error: any): any {
    return this.impl.ensureAllRowsPromise().catch(error);
  }

  // tslint:disable-next-line no-any
  finally(callback: () => void): any {
    return this.impl.ensureAllRowsPromise().finally(callback);
  }

  get [Symbol.toStringTag](): string {
    return 'Promise<WaitableQueryResult>';
  }
}

export function createQueryResult(): QueryResult & Promise<QueryResult> & WritableQueryResult {
  return new WaitableQueryResultImpl();
}