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

///////////////////////////////////////////////////////////////////////////////
// THIS FILE IS A DUPE AND SHOULD BE DELETED, I moved to query_result.ts
///////////////////////////////////////////////////////////////////////////////

import * as protobuf from 'protobufjs/minimal';

import {assertExists, assertTrue} from '../base/logging';
import {utf8Decode} from '../base/string_utils';

import {Row, RowIterator} from './query_iterator';
import {QueryResultImpl} from './query_result';

const TAG_LEN_DELIM = 2;

// This has to match CellType in trace_processor.proto.
enum CellType {
  CELL_NULL = 1,
  CELL_VARINT = 2,
  CELL_FLOAT64 = 3,
  CELL_STRING = 4,
  CELL_BLOB = 5,
}

export class StreamingRowIterator<T extends Row> implements RowIterator<T> {
  row: T;  // TODO explain this is the result object.
  private isValid = false;

  // TODO rename to something else as this is an input but looks like an output.
  private result: QueryResultImpl;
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

  // These fields are cached from the parent QueryResult object to avoid double
  // indirection layers in hot paths.
  private batch?: Uint8Array = undefined;
  private numColumns = 0;  // cached
  private columnNames: string[] = [];
  // A reverse index that allows to map key names into column indexes.
  private columnNamesIndex: {[key: string]: number} = {};

  constructor(querySpec: T, res: QueryResultImpl) {
    this.row = querySpec;
    this.result = res;
    this.next();  // TODO, weird but I guess this is the current pattern.

    // TODO check column names. Also types? but seems expensive.
  }

  valid(): boolean {
    return this.isValid;
  }

  next(): void {
    this.isValid = this.fetchNext();  // TODO simplify
  }

  get eof() {
    return this.result.allBatchesReceived;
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

  // Moves the cursor next by one row. This must be called before accessing the
  // first row in the result.
  // Returns true if the row is fetched and the iterator can be used,
  //         false if no row is available.
  // When this returns false, two cases are possible:
  // - eof() = true: We reached the end of the result set.
  // - eof() = false: We reached the end of the current batch, but more rows
  //   might come later on. The caller should call waitNextBatch().
  fetchNext(): boolean {
    const numColumns = this.numColumns;
    if (this.cellsOff + numColumns > this.cellsEnd) {
      if (!this.tryMoveToNextBatch()) return false;
      // throw new Error('TODO DNS do something here');
    }

    // Read the current row.
    for (let i = 0; i < numColumns; i++) {
      const cellType = this.batch![this.cellsOff++];
      const colName = this.columnNames[i];

      // See https://github.com/microsoft/TypeScript/issues/31661 for why we
      // need the "as Row" here.
      const curRow = this.row as Row;

      switch (cellType) {
        case CellType.CELL_NULL:
          curRow[colName] = null;
          break;

        case CellType.CELL_VARINT:
          curRow[colName] =
              this.varIntReader!.int32();  // TODO DNS deal with this
          break;

        case CellType.CELL_FLOAT64:
          curRow[colName] = this.float64![this.float64off++];
          break;

        case CellType.CELL_STRING:
          curRow[colName] = this.stringCells[this.stringOff++];
          break;

        case CellType.CELL_BLOB:
          const blob = this.blobs[this.blobOff++];
          throw new Error(`TODO implement BLOB support (${blob})`);
          // curRow[colName] = blob;
          break;

        default:
          throw new Error('Invalid cell type');  // TODO DNS future proof?
      }
    }  // For (cells)
    return true;
  }
}
