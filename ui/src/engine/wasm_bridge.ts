// Copyright (C) 2018 The Android Open Source Project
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

import {defer} from '../base/deferred';
import {assertTrue} from '../base/logging';
import * as init_trace_processor from '../gen/trace_processor';

// The Initialize() call will allocate a buffer of REQ_BUF_SIZE bytes which
// will be used to copy the input request data. This is to avoid passing the
// input data on the stack, which has a limited (~1MB) size.
// The buffer will be allocated by the C++ side and reachable at
// HEAPU8[reqBufferAddr, +REQ_BUFFER_SIZE].
const REQ_BUF_SIZE = 32 * 1024 * 1024;

function writeToUIConsole(line: string) {
  console.log(line);
}

export interface WasmBridgeRequest {
  id: number;
  methodName: string;
  data: Uint8Array;
}

export interface WasmBridgeResponse {
  id: number;
  aborted: boolean;  // If true the WASM module crashed.
  data: Uint8Array;
  hasMore: boolean;
}

export type WasmResponseHandler = (resp: WasmBridgeResponse) => void;

export class WasmBridge {
  // When this promise has resolved it is safe to call callWasm.
  whenInitialized: Promise<void>;
  wasmResponseHandler: WasmResponseHandler;

  private aborted: boolean;
  private currentRequestId = -1;
  private connection: init_trace_processor.Module;
  private reqBufferAddr = 0;


  constructor(
      init: init_trace_processor.InitWasm, respHandler: WasmResponseHandler) {
    this.wasmResponseHandler = respHandler;
    this.aborted = false;

    const deferredRuntimeInitialized = defer<void>();
    this.connection = init({
      locateFile: (s: string) => s,
      print: writeToUIConsole,
      printErr: writeToUIConsole,
      onRuntimeInitialized: () => deferredRuntimeInitialized.resolve(),
      onAbort: () =>  {
        this.aborted = true;
        if (this.currentRequestId >= 0) {
          this.respondWithAbort(this.currentRequestId);
        }
      }
    });
    this.whenInitialized = deferredRuntimeInitialized.then(() => {
      const fn = this.connection.addFunction(this.onReply.bind(this), 'iiii');
      this.reqBufferAddr = this.connection.ccall(
          'Initialize',
          /*return=*/ 'number',
          /*args=*/['number', 'number', 'number'],
          [fn, REQ_BUF_SIZE]);
    });
  }

  callWasm(req: WasmBridgeRequest) {
    if (this.aborted) {
      this.respondWithAbort(req.id);
      return;
    }
    assertTrue(req.data.length <= REQ_BUF_SIZE);
    const endAddr = this.reqBufferAddr + req.data.length;
    this.connection.HEAPU8.subarray(this.reqBufferAddr, endAddr).set(req.data);
    this.currentRequestId = req.id;
    this.connection.ccall(
        req.methodName,    // C method name.
        'void',            // Return type.
        ['number'],        // Arg types.
        [req.data.length]  // Args.
    );

    // The called C++ code in wasm_bridge.cc will invoke onReply (below) within
    // the same call stack (i.e. before ccall returns).

    this.currentRequestId = -1;
  }

  // This is invoked from ccall in the same call stack as callWasm.
  private onReply(heapPtr: number, size: number, hasMore: boolean) {
    assertTrue(this.currentRequestId >= 0);
    const data = this.connection.HEAPU8.slice(heapPtr, heapPtr + size);
    this.wasmResponseHandler({
      id: this.currentRequestId,
      aborted: false,
      data,
      hasMore,
    });
  }

  private respondWithAbort(id: number) {
    assertTrue(id >= 0);
    this.wasmResponseHandler({
      id,
      aborted: true,
      data: new Uint8Array(),
      hasMore: false,
    });
  }
}
