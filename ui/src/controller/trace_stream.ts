// Copyright (C) 2019 The Android Open Source Project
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

import {Writer} from 'protobufjs/minimal';

import {defer, Deferred} from '../base/deferred';
import {assertExists, assertTrue} from '../base/logging';
import {RecordingChunk} from '../common/recordingV2/recording_interfaces_v2';
import {TraceRecordingSource} from '../common/state';
import {perfetto} from '../gen/protos';

declare type ISlice = perfetto.protos.ReadBuffersResponse.ISlice;

const SLICE_SIZE = 32 * 1024 * 1024;

// The object returned by TraceStream.readChunk() promise.
export interface TraceChunk {
  data: Uint8Array;
  eof: boolean;
  bytesRead: number;
  bytesTotal?: number;
}

// Base interface for loading trace data in chunks.
// The caller has to call readChunk() until TraceChunk.eof == true.
export interface TraceStream {
  readChunk(): Promise<TraceChunk>;
}

// Loads a trace from a File object. For the "open file" use case.
export class TraceFileStream implements TraceStream {
  private traceFile: Blob;
  private reader: FileReader;
  private pendingRead?: Deferred<TraceChunk>;
  private bytesRead = 0;

  constructor(traceFile: Blob) {
    this.traceFile = traceFile;
    this.reader = new FileReader();
    this.reader.onloadend = () => this.onLoad();
  }

  onLoad() {
    const res = assertExists(this.reader.result) as ArrayBuffer;
    const pendingRead = assertExists(this.pendingRead);
    this.pendingRead = undefined;
    if (this.reader.error) {
      pendingRead.reject(this.reader.error);
      return;
    }
    this.bytesRead += res.byteLength;
    pendingRead.resolve({
      data: new Uint8Array(res),
      eof: this.bytesRead >= this.traceFile.size,
      bytesRead: this.bytesRead,
      bytesTotal: this.traceFile.size,
    });
  }

  readChunk(): Promise<TraceChunk> {
    const sliceEnd = Math.min(this.bytesRead + SLICE_SIZE, this.traceFile.size);
    const slice = this.traceFile.slice(this.bytesRead, sliceEnd);
    this.pendingRead = defer<TraceChunk>();
    this.reader.readAsArrayBuffer(slice);
    return this.pendingRead;
  }
}

// Loads a trace from an ArrayBuffer. For the window.open() + postMessage
// use-case, used by other dashboards (see post_message_handler.ts).
export class TraceBufferStream implements TraceStream {
  private traceBuf: ArrayBuffer;
  private bytesRead = 0;

  constructor(traceBuf: ArrayBuffer) {
    this.traceBuf = traceBuf;
  }

  readChunk(): Promise<TraceChunk> {
    assertTrue(this.bytesRead <= this.traceBuf.byteLength);
    const len = Math.min(SLICE_SIZE, this.traceBuf.byteLength - this.bytesRead);
    const data = new Uint8Array(this.traceBuf, this.bytesRead, len);
    this.bytesRead += len;
    return Promise.resolve({
      data,
      eof: this.bytesRead >= this.traceBuf.byteLength,
      bytesRead: this.bytesRead,
      bytesTotal: this.traceBuf.byteLength,
    });
  }
}

// Loads a stream from a URL via fetch(). For the permalink (?s=UUID) and
// open url (?url=http://...) cases.
export class TraceHttpStream implements TraceStream {
  private bytesRead = 0;
  private bytesTotal = 0;
  private uri: string;
  private httpStream?: ReadableStreamReader<Uint8Array>;

  constructor(uri: string) {
    assertTrue(uri.startsWith('http://') || uri.startsWith('https://'));
    this.uri = uri;
  }

  async readChunk(): Promise<TraceChunk> {
    // Initialize the fetch() job on the first read request.
    if (this.httpStream === undefined) {
      const response = await fetch(this.uri);
      if (response.status !== 200) {
        throw new Error(`HTTP ${response.status} - ${response.statusText}`);
      }
      const len = response.headers.get('Content-Length');
      this.bytesTotal = len ? Number.parseInt(len, 10) : 0;
      this.httpStream = response.body!.getReader();
    }

    let eof = false;
    let bytesRead = 0;
    const chunks = [];

    // httpStream can return very small chunks which can slow down
    // TraceProcessor. Here we accumulate chunks until we get at least 32mb
    // or hit EOF.
    while (!eof && bytesRead < 32 * 1024 * 1024) {
      const res = await this.httpStream.read();
      if (res.value) {
        chunks.push(res.value);
        bytesRead += res.value.length;
      }
      eof = res.done;
    }

    let data;
    if (chunks.length === 1) {
      data = chunks[0];
    } else {
      // Stitch all the chunks into one big array:
      data = new Uint8Array(bytesRead);
      let offset = 0;
      for (const chunk of chunks) {
        data.set(chunk, offset);
        offset += chunk.length;
      }
    }

    this.bytesRead += data.length;

    return {
      data,
      eof,
      bytesRead: this.bytesRead,
      bytesTotal: this.bytesTotal,
    };
  }
}

const PROTO_LEN_DELIMITED_WIRE_TYPE = 2;
const TRACE_PACKET_PROTO_ID = 1;
const TRACE_PACKET_PROTO_TAG =
    (TRACE_PACKET_PROTO_ID << 3) | PROTO_LEN_DELIMITED_WIRE_TYPE;

/* The recording logic writes the trace into this class. This class stores the
 *  trace slices until they are querried by the trace processor. If the trace
 *  is smaller than 128MB, we store it entirely so we can cache it.
 */
export class TraceRecordingStream implements TraceStream {
  private static MAX_CACHEABLE_SIZE = 128 * 1024 * 1024;  // 128MB
  private bytesRead = 0;
  private bytesWritten = 0;
  private _traceRecordingSource?: TraceRecordingSource;
  private hasTraceEnded = false;
  private storedSlices: ISlice[] = [];
  private firstUnreadSlice = 0;

  set traceRecordingSource(traceRecordingSource: TraceRecordingSource) {
    this._traceRecordingSource = traceRecordingSource;
  }

  /* This method will store slices as they become available as part of the recording.
   * It is called by the trace recording code.
   */
  writeChunk(recordingChunk: RecordingChunk) {
    this.hasTraceEnded = recordingChunk.isLastChunk;
    for (const slice of recordingChunk.slices) {
      this.bytesWritten += slice.data!.length;
      this.storedSlices.push(slice);
    }
  }

  /* This method will return all stored packets. It is called by the logic
   * which streams the trace into the trace processor.
   */
  async readChunk(): Promise<TraceChunk> {
    let chunk = this.composeChunk();
    // if the trace becomes larger than the maximum cacheable size, we throw
    // away already read slices
    if (this.bytesWritten > TraceRecordingStream.MAX_CACHEABLE_SIZE) {
      this.storedSlices = this.storedSlices.slice(
          this.firstUnreadSlice, this.storedSlices.length);
      this.firstUnreadSlice = 0;
    } else if (this.hasTraceEnded) {
      // If we finished tracing and the trace is cacheable, we take
      // assemble the entire trace and return it.
      const traceRecordingSource = assertExists(this._traceRecordingSource);
      if (this.firstUnreadSlice === 0) {
        traceRecordingSource.buffer = chunk;
      } else {
        this.firstUnreadSlice = 0;
        traceRecordingSource.buffer = this.composeChunk();
      }
    }

    return Promise.resolve({
      data: chunk,
      eof: this.hasTraceEnded,
      bytesRead: this.bytesRead,
    });
  }

  /* This method goes through stored slices and creates all possible packets.
   * It puts the packets in a trace and returns the trace.
   */
  private composeChunk() {
    const traceProtoWriter = Writer.create();
    for (let i = this.firstUnreadSlice; i < this.storedSlices.length; i++) {
      if (this.storedSlices[i].lastSliceForPacket) {
        let bufferSize = 0;
        for (let j = this.firstUnreadSlice; j <= i; j++) {
          bufferSize += this.storedSlices[j].data!.length;
        }
        const tracePacket = new Uint8Array(bufferSize);
        let written = 0;
        for (let j = this.firstUnreadSlice; j <= i; j++) {
          const data = this.storedSlices[j].data!;
          tracePacket.set(data, written);
          written += data.length;
        }
        console.log('tracePacket: ' + JSON.stringify(tracePacket));
        traceProtoWriter.uint32(TRACE_PACKET_PROTO_TAG);
        traceProtoWriter.bytes(tracePacket);
        this.bytesRead += bufferSize + 2;
        this.firstUnreadSlice = i + 1;
        break; //TODO: remove this, it's only for debugging(sending one packet at a time)
      }
    }
    return traceProtoWriter.finish();
  }
}
