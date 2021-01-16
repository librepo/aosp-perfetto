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

import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../base/deferred';
import {assertExists, assertTrue} from '../base/logging';
import {perfetto} from '../gen/protos';

import {
  ComputeMetricArgs,
  ComputeMetricResult,
  RawQueryArgs,
  RawQueryResult
} from './protos';
import {slowlyCountRows} from './query_iterator';
import {TimeSpan} from './time';

import TraceProcessorRpc = perfetto.protos.TraceProcessorRpc;
import TPM = perfetto.protos.TraceProcessorRpc.TraceProcessorMethod;

export interface LoadingTracker {
  beginLoading(): void;
  endLoading(): void;
}

export class NullLoadingTracker implements LoadingTracker {
  beginLoading(): void {}
  endLoading(): void {}
}

export class QueryError extends Error {}

// TODO explain ring buffer and long term plans with SharedArrayBuffer.

/**
 * Abstract interface of a trace proccessor.
 * This is the TypeScript equivalent of src/trace_processor/rpc.h.
 *
 * Engine also defines helpers for the most common service methods
 * (e.g. query).
 */
export abstract class Engine {
  abstract readonly id: string;
  private _cpus?: number[];
  private _numGpus?: number;
  private loadingTracker: LoadingTracker;
  private txSeqId = 0;
  private rxSeqId = 0;
  private rxBuf = new Uint8Array(1024);
  private rxBufStart = 0;
  private rxBufEnd = 0;
  private pendinigParses = new Array<Deferred<void>>();
  private pendinigEOFs = new Array<Deferred<void>>();
  private pendingRawQueries = new Array<Deferred<RawQueryResult>>();
  private pendingRestoreTables = new Array<Deferred<void>>();
  private pendingComputeMetrics = new Array<Deferred<ComputeMetricResult>>();


  constructor(tracker?: LoadingTracker) {
    this.loadingTracker = tracker ? tracker : new NullLoadingTracker();
  }

  // TODO comment.
  abstract rpcSendBytes(data: Uint8Array): void;

  /**
   * Push trace data into the engine. The engine is supposed to automatically
   * figure out the type of the trace (JSON vs Protobuf).
   */
  parse(data: Uint8Array): Promise<void> {
    const asyncRes = defer<void>();
    this.pendinigParses.push(asyncRes);
    const rpc = TraceProcessorRpc.create();
    rpc.request = TPM.TPM_APPEND_TRACE_DATA;
    rpc.appendTraceData = data;  // TODO DNS fastpath this.
    this.rpcSend(rpc);
    return asyncRes;  // Linearize with the worker.
  }

  notifyEof(): Promise<void> {
    const asyncRes = defer<void>();
    this.pendinigEOFs.push(asyncRes);
    const rpc = TraceProcessorRpc.create();
    rpc.request = TPM.TPM_FINALIZE_TRACE_DATA;
    this.rpcSend(rpc);
    return asyncRes;  // Linearize with the worker.
  }

  restoreInitialTables(): Promise<void> {
    const asyncRes = defer<void>();
    this.pendingRestoreTables.push(asyncRes);
    const rpc = TraceProcessorRpc.create();
    rpc.request = TPM.TPM_RESTORE_INITIAL_TABLES;
    this.rpcSend(rpc);
    return asyncRes;  // Linearize with the worker.
  }

  // This method is for noncritical queries that shouldn't throw an error
  // on failure. The caller must handle the failure.
  uncheckedQuery(sqlQuery: string): Promise<RawQueryResult> {
    const asyncRes = defer<RawQueryResult>();
    this.pendingRawQueries.push(asyncRes);
    const rpc = TraceProcessorRpc.create();
    rpc.request = TPM.TPM_QUERY_RAW_DEPRECATED;
    rpc.rawQueryArgs = new RawQueryArgs();
    rpc.rawQueryArgs.sqlQuery = sqlQuery;
    rpc.rawQueryArgs.timeQueuedNs = Math.floor(performance.now() * 1e6);
    this.loadingTracker.beginLoading();  // TODO move to rpcSend.
    this.rpcSend(rpc);
    return asyncRes;
  }

  /**
   * Shorthand for sending a SQL query to the engine.
   * Deals with {,un}marshalling of request/response args.
   */
  async query(sqlQuery: string): Promise<RawQueryResult> {
    const result = await this.uncheckedQuery(sqlQuery);
    if (result.error) {
      throw new QueryError(`Query error "${sqlQuery}": ${result.error}`);
    }
    return result;
  }

  async queryOneRow(query: string): Promise<number[]> {
    const result = await this.query(query);
    const res: number[] = [];
    if (slowlyCountRows(result) === 0) return res;
    for (const col of result.columns) {
      if (col.longValues!.length === 0) {
        console.error(
            `queryOneRow should only be used for queries that return long values
             : ${query}`);
        throw new Error(
            `queryOneRow should only be used for queries that return long values
             : ${query}`);
      }
      res.push(+col.longValues![0]);
    }
    return res;
  }

  /**
   * Shorthand for sending a compute metrics request to the engine.
   * Deals with {,un}marshalling of request/response args.
   */
  async computeMetric(metrics: string[]): Promise<ComputeMetricResult> {
    const asyncRes = defer<ComputeMetricResult>();
    this.pendingComputeMetrics.push(asyncRes);
    const rpc = TraceProcessorRpc.create();
    rpc.request = TPM.TPM_COMPUTE_METRIC;
    const args = rpc.computeMetricArgs = new ComputeMetricArgs();
    args.metricNames = metrics;
    args.format = ComputeMetricArgs.ResultFormat.TEXTPROTO;
    this.rpcSend(rpc);
    return asyncRes;
  }

  private rpcSend(rpc: TraceProcessorRpc) {
    rpc.seq = ++this.txSeqId;
    console.debug('Req', rpc.seq, rpc.request);  // DNS

    const writer = protobuf.Writer.create();
    writer.fixed32(0);  // Reserve 4B for the size header. Filled at the end.
    TraceProcessorRpc.encode(rpc, writer);
    const encoded = writer.finish();

    // Backfill the message length.
    const len = writer.len - 4;
    encoded[0] = len & 255;
    encoded[1] = len >>> 8 & 255;
    encoded[2] = len >>> 16 & 255;
    encoded[3] = len >>> 24;

    this.rpcSendBytes(encoded);
  }

  onRpcRecv(data: Uint8Array) {
    // TODO explain that messages have to be contiguous and we use this as a
    // ring buffer.
    const nextEnd = this.rxBufEnd + data.length;
    if (nextEnd > this.rxBuf.length) {
      // Expand.
      let newCapacity = this.rxBuf.length;
      while (newCapacity < nextEnd) newCapacity *= 2;
      const newBuf = new Uint8Array(newCapacity);
      newBuf.set(this.rxBuf);
      this.rxBuf = newBuf;
    }
    // Append data at the end.
    this.rxBuf.set(data, this.rxBufEnd);
    this.rxBufEnd += data.length;

    // Now check if we one or more messages available and if so decode them.
    const kHeaderLen = 4;
    for (;;) {
      const rxBufAvail = this.rxBufEnd - this.rxBufStart;
      if (rxBufAvail < kHeaderLen) {
        break;  // Can't even read the header with the length.
      }
      // Note: the "size" header doesn't include the 4 bytes of the header
      // itself (i.e. it's just the size of the proto-encoded payload).
      const msgLen = readU32(this.rxBuf, this.rxBufStart);
      const kMaxMsgSize =
          64 * 1024 * 1024;  // Keep in sync with rpc_channel.cc.
      if (msgLen > kMaxMsgSize) {
        throw new Error(
            `TraceProcessor RPC message is ${msgLen} bytes, ` +
            `which is > kMaxMsgSize (${kMaxMsgSize}).`);
      }
      if (msgLen < rxBufAvail - kHeaderLen) {
        // Didn't get yet the full message. e.g.:
        // [05 00 00 00] [01 02 03]  <-- 2 bytes are still missing.
        break;
      }
      const msgStart = this.rxBufStart + kHeaderLen;
      this.rxBufStart += kHeaderLen + msgLen;
      this.parseMsg(this.rxBuf, msgStart, msgLen);
    }

    // If we got to the end of the ring buffer (But only if there are no
    // messages queued), create a new one. This is a tradeoff with minimizing
    // the number of array buffers the browser have to keep around vs memory
    // overhead.
    // TODO also explain that these buffers will not go immediately but will be
    // held by the query result data.
    const kThresh = 8 * 1024 * 1024;
    // TODO this should be kThresh + 128K or similar.
    if (this.rxBufStart === this.rxBufEnd && this.rxBufEnd >= kThresh) {
      this.rxBuf = new Uint8Array(kThresh);
      this.rxBufStart = this.rxBufEnd = 0;
    }
  }


  // buf[start, len] points to the proto-encoded bytes for the TraeProcessorRpc
  // message, without the 4 bytes header that tell the size of the message.
  private parseMsg(buf: Uint8Array, start: number, len: number) {
    perfetto.protos.TraceProcessorRpc.create();
    // perfetto.protos.QueryResult.decode =
    const reader = protobuf.Reader.create(buf);
    reader.pos = start;
    reader.len = start + len;  // Protobuf.js's "len" is really "end".

    // TODO explain.
    let queryResultStart = 0;
    let queryResultLen = 0;
    perfetto.protos.QueryResult.decode =
        (reader: protobuf.Reader, length: number) => {
          queryResultStart = reader.pos;
          queryResultLen = length;
          return perfetto.protos.QueryResult.create();
        };

    // const queryResult : Uint8Array | undefined = undefined;
    if (queryResultLen !== 0) {
      console.log(queryResultStart);
      // TODO do somethinig here.
    }
    const rpc = TraceProcessorRpc.decode(reader, len);

    assertTrue(rpc.seq === this.rxSeqId + 1);
    this.rxSeqId = rpc.seq;

    console.debug('Resp', this.rxSeqId, rpc.response);  // DNS
    switch (rpc.response) {
      case TPM.TPM_APPEND_TRACE_DATA:
        assertExists(this.pendinigParses.shift()).resolve();
        break;
      case TPM.TPM_FINALIZE_TRACE_DATA:
        assertExists(this.pendinigEOFs.shift()).resolve();
        break;
      case TPM.TPM_RESTORE_INITIAL_TABLES:
        assertExists(this.pendingRestoreTables.shift()).resolve();
        break;
      case TPM.TPM_QUERY_RAW_DEPRECATED:
        const queryRes = assertExists(rpc.rawQueryResult) as RawQueryResult;
        assertExists(this.pendingRawQueries.shift()).resolve(queryRes);
        break;
      case TPM.TPM_COMPUTE_METRIC:
        const metricRes = assertExists(rpc.metricResult) as ComputeMetricResult;
        if (metricRes.error && metricRes.error.length > 0) {
          throw new Error(`ComputeMetric() error: ${metricRes.error}`);
        }
        assertExists(this.pendingComputeMetrics.shift()).resolve(metricRes);
        break;
      default:
        break;
    }  // switch(rpc.response);

    if (this.pendingRawQueries.length === 0) {
      this.loadingTracker.endLoading();
    }
  }

  /////////////////////////////////////////////////////////////////////////////

  // TODO(hjd): When streaming must invalidate this somehow.
  async getCpus(): Promise<number[]> {
    if (!this._cpus) {
      const result =
          await this.query('select distinct(cpu) from sched order by cpu;');
      if (slowlyCountRows(result) === 0) return [];
      this._cpus = result.columns[0].longValues!.map(n => +n);
    }
    return this._cpus;
  }

  async getNumberOfGpus(): Promise<number> {
    if (!this._numGpus) {
      const result = await this.query(`
        select count(distinct(gpu_id)) as gpuCount
        from gpu_counter_track
        where name = 'gpufreq';
      `);
      this._numGpus = +result.columns[0].longValues![0];
    }
    return this._numGpus;
  }

  // TODO: This should live in code that's more specific to chrome, instead of
  // in engine.
  async getNumberOfProcesses(): Promise<number> {
    const result = await this.query('select count(*) from process;');
    return +result.columns[0].longValues![0];
  }

  async getTraceTimeBounds(): Promise<TimeSpan> {
    const query = `select start_ts, end_ts from trace_bounds`;
    const res = (await this.queryOneRow(query));
    return new TimeSpan(res[0] / 1e9, res[1] / 1e9);
  }
}

function readU32(data: Uint8Array, off = 0) {
  return (data[off] | data[off + 1] << 8 | data[off + 2] << 16 |
          data[off + 3] << 24) >>>
      0;
}
