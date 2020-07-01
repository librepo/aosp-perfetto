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

// import {perfetto} from '../gen/protos';
import * as protobuf from 'protobufjs/minimal';
import {read as utf8Read} from '@protobufjs/utf8';

// import ResultProto = perfetto.protos.QueryResult;
import { assertExists, assertTrue } from '../base/logging';

const TAG_LEN_DELIM = 2;

// TextDecoder requires the full DOM and isn't available in tests.
const decoderForTests = {
  decode: (buf: Uint8Array) => utf8Read(buf, 0, buf.length)
};
const UTF8Decoder = self.TextDecoder !== undefined ? new TextDecoder('utf-8') : decoderForTests;

export class QueryResult {
  batches : ArrayBuffer[] = [];

  // Called by the client.
  getIterator() : QueryIterator {
    return new QueryIterator(this);
  }

  // Called by ... TODO
  appendBatch(batch: ArrayBuffer) {
    this.batches.push(batch);
  }

  // TODO callback
}

// TODO change RPC and make sure that it will return whole rows and not stop
// to 1/3 cells of last row.

export class QueryIterator {
  private result : QueryResult;
  private curBatchIdx = 0;
  private curBatch? : Uint8Array;
  private reader : protobuf.Reader;
  private numColumns = 0;
  private columns : string[];
  isLastBatch = false;

  /*private*/ error ?: string = undefined;
  /*private*/ varIntReader? : protobuf.Reader;
  /*private*/ cellsOff = 0;
  /*private*/ cellsEnd = 0;
  /*private*/ float64off = 0;
  /*private*/ float64end = 0;
  /*private*/ blobs : Uint8Array[] = [];
  /*private*/ stringCells : string[] = [];

  constructor(result_ : QueryResult) {
    this.result = result_;
    const arrBuf = assertExists(this.result.batches[this.curBatchIdx]);
    const arr8 = new Uint8Array(arrBuf);
    this.reader = protobuf.Reader.create(arr8);
    this.columns = [];
    this.numColumns = 0;
    // TODO reset the rest.
  }

  setup() {
    const reader = this.reader;
    assertTrue(reader.pos === 0);
    const end = reader.pos + reader.len;
    const batches = [];

    // Iterate over the outer QueryResult proto.
    while (reader.pos < end) {
      const tag = reader.uint32();
      switch (tag >>> 3) {
        case 1:  // column_names
          this.columns.push(reader.string());
          this.numColumns = this.columns.length;  // Cache the value, fastpath.
          break;
        case 2:  // error
          this.error = reader.string();
          break;
        case 3: // batch
          const batchLen = reader.uint32();
          batches.push([reader.pos, batchLen]);
          break;
        default:
          reader.skipType(tag & 7);
          break;
      }  // switch (tag)
    }  // while (pos < end)

    // Iterate over each batch (QueryResult.CellsBatch). Most results consist of
    // one batch only.
    for (const batchBounds of batches) {
      reader.pos = batchBounds[0];
      const end = reader.pos + batchBounds[1];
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
            const floatLen = reader.uint32();
            assertTrue(reader.pos % 8 === 0);
            assertTrue(floatLen % 8 === 0);
            this.float64off = ~~(reader.pos / 8);
            this.float64end = ~~((reader.pos + floatLen) / 8);
            this.reader.pos += floatLen;
            break;

          case 4:  // blob_cells: one entry per blob.
            assertTrue((tag & 7) === TAG_LEN_DELIM);
            // protobufjs's bytes() under the hoods calls slice() and creates
            // a copy. Fine here as blobs are rare and not a fastpath.
            this.blobs.push(reader.bytes());
            break;

          case 5:  // string_cells: all the string concatenated with \0s.
            assertTrue((tag & 7) === TAG_LEN_DELIM);
            const strLen = reader.uint32();
            assertTrue(reader.pos + strLen <= end);
            const subArr = reader.buf.subarray(reader.pos, reader.pos + strLen);
            assertTrue(subArr.length === strLen);
            this.stringCells = UTF8Decoder.decode(subArr).split('\0');
            break;

          case 6:  // is_last_batch (boolean).
            this.isLastBatch = reader.bool();
            break;

          default:
            reader.skipType(tag & 7);
            break;
        }  // switch(tag)
      }
    } // while (pos < end)
  }

  next() {
    if (this.cellsOff >= this.cellsEnd) {
      throw new Error('TODO DNS do something here');
    }

    // Read the current row.
    for (let i = 0; i < this.numColumns; i++) {
      const cellType = this.curBatch![this.cellsOff++];
      switch(cellType) {
        case 1:  // CELL_NULL
          break;

        case 2:  // CELL_VARINT
          break;

        case 3:  // CELL_FLOAT64
          break;

        case 4:  // CELL_STRING
         break;

        case 5:  // CELL_BLOB
          break;

        default:
          throw new Error('Invalid cell type'); // TODO DNS future proof?
          break;
      }
    }

  }
}
