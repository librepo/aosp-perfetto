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

import {assertExists, assertTrue} from '../base/logging';
import {createStream, Stream} from '../base/stream';
import {WasmBridgeRequest, WasmBridgeResponse} from '../engine/wasm_bridge';

import {Engine, LoadingTracker} from './engine';

const activeWorkers = new Map<string, Worker>();
let warmWorker: null|Worker = null;

function createWorker(): Worker {
  return new Worker('engine_bundle.js');
}

// Take the warm engine and start creating a new WASM engine in the background
// for the next call.
export function createWasmEngine(id: string): Worker {
  if (warmWorker === null) {
    throw new Error('warmupWasmEngine() not called');
  }
  if (activeWorkers.has(id)) {
    throw new Error(`Duplicate worker ID ${id}`);
  }
  const activeWorker = warmWorker;
  warmWorker = createWorker();
  activeWorkers.set(id, activeWorker);
  return activeWorker;
}

export function destroyWasmEngine(id: string) {
  if (!activeWorkers.has(id)) {
    throw new Error(`Cannot find worker ID ${id}`);
  }
  activeWorkers.get(id)!.terminate();
  activeWorkers.delete(id);
}

/**
 * It's quite slow to compile WASM and (in Chrome) this happens every time
 * a worker thread attempts to load a WASM module since there is no way to
 * cache the compiled code currently. To mitigate this we can always keep a
 * WASM backend 'ready to go' just waiting to be provided with a trace file.
 * warmupWasmEngineWorker (together with getWasmEngineWorker)
 * implement this behaviour.
 */
export function warmupWasmEngine(): void {
  if (warmWorker !== null) {
    throw new Error('warmupWasmEngine() already called');
  }
  warmWorker = createWorker();
}

interface PendingRequest {
  id: number;
  respStream: Stream<Uint8Array>;
  // respHandler: Deferred<Uint8Array>; TODO dns
}

/**
 * This implementation of Engine uses a WASM backend hosted in a separate
 * worker thread.
 */
export class WasmEngineProxy extends Engine {
  readonly id: string;
  private readonly worker: Worker;
  private pendingRequests = new Array<PendingRequest>();
  private nextRequestId = 0;

  constructor(id: string, worker: Worker, loadingTracker?: LoadingTracker) {
    super(loadingTracker);
    this.id = id;
    this.worker = worker;
    this.worker.onmessage = this.onMessage.bind(this);
  }

  async parse(reqData: Uint8Array): Promise<void> {
    // We don't care about the response data (the method is actually a void). We
    // just want to linearize and wait for the call to have been completed on
    // the worker.
    await this.queueSingleRequest('trace_processor_parse', reqData);
  }

  async notifyEof(): Promise<void> {
    // We don't care about the response data (the method is actually a void). We
    // just want to linearize and wait for the call to have been completed on
    // the worker.
    await this.queueSingleRequest(
        'trace_processor_notify_eof', new Uint8Array());
  }

  restoreInitialTables(): Promise<void> {
    // We should never get here, restoreInitialTables() should be called only
    // when using the HttpRpcEngine.
    throw new Error('restoreInitialTables() not supported by the WASM engine');
  }

  streamingQuery(queryArgs: Uint8Array): Stream<Uint8Array> {
    return this.queueRequest('trace_processor_query', queryArgs);
  }

  // DEPRECATED. Use streamingQuery intead.
  rawQuery(rawQueryArgs: Uint8Array): Promise<Uint8Array> {
    return this.queueSingleRequest('trace_processor_raw_query', rawQueryArgs);
    // const stream = this.queueRequest('trace_processor_raw_query',
    // rawQueryArgs); const promise = defer<Uint8Array>(); let mergedResult :
    // Uint8Array | undefined = undefined;

    // // The stream reader attached to the result will concatenate the result
    // // buffers and return it
    // stream.attachStreamReader((evt: StreamEvent<Uint8Array>) => {
    //   if (evt.error !== undefined) {
    //     promise.reject(evt.error);
    //     return;
    //   }
    //   if (evt.data !== undefined) {
    //     if (mergedResult === undefined) {
    //       mergedResult = evt.data;
    //     } else {
    //       const oldArr = mergedResult!;
    //       mergedResult = new Uint8Array(oldArr.length + evt.data.length);
    //       mergedResult.set(oldArr);
    //       mergedResult.set(evt.data, /*offset=*/oldArr.length);
    //     }
    //     if (evt.eof) {
    //       promise.resolve(mergedResult);
    //       return;
    //     }
    //   }
    // });
    // return promise;
  }

  rawComputeMetric(rawComputeMetric: Uint8Array): Promise<Uint8Array> {
    return this.queueSingleRequest(
        'trace_processor_compute_metric', rawComputeMetric);
  }

  async enableMetatrace(): Promise<void> {
    await this.queueSingleRequest(
        'trace_processor_enable_metatrace', new Uint8Array());
  }

  disableAndReadMetatrace(): Promise<Uint8Array> {
    return this.queueSingleRequest(
        'trace_processor_disable_and_read_metatrace', new Uint8Array());
  }

  // Enqueues a request to the worker queue via postMessage(). The returned
  // stream will be pumped as the worker replies to the postMessage() with the
  // paylad of the response, a proto-encoded object which wraps the
  // method return value (e.g., RawQueryResult for SQL query results).
  private queueRequest(methodName: string, reqData: Uint8Array):
      Stream<Uint8Array> {
    const respStream = createStream<Uint8Array>();
    const id = this.nextRequestId++;
    const request: WasmBridgeRequest = {id, methodName, data: reqData};
    this.pendingRequests.push({id, respStream});
    this.worker.postMessage(request);
    return respStream;
  }

  // Like queueRequest() but for requests where we expect the response to be
  // exactly one.
  private async queueSingleRequest(methodName: string, reqData: Uint8Array):
      Promise<Uint8Array> {
    const stream = this.queueRequest(methodName, reqData);
    const resp = await stream.waitOne();
    assertTrue(stream.eof());
    return resp;
  }

  onMessage(m: MessageEvent) {
    const response = m.data as WasmBridgeResponse;
    // Note: one request can receive more than one response (e.g. queries that
    // return lot of rows and get batched).
    const request = assertExists(this.pendingRequests[0]);
    if (!response.hasMore) {
      this.pendingRequests.shift();
    }

    // Requests should be executed and ACKed by the worker in the same order
    // they came in.
    assertTrue(request.id === response.id);

    // If the Wasm call fails (e.g. hits a PERFETTO_CHECK) it will throw an
    // error in wasm_bridge.ts and show the crash dialog. In no case we can
    // gracefully handle a Wasm crash, so we fail fast there rather than
    // propagating the error here rejecting the promise.
    request.respStream.append(response.data, response.hasMore);
  }
}
