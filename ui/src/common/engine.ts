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

import {
  ComputeMetricArgs,
  ComputeMetricResult,
  RawQueryArgs,
  RawQueryResult,
  GetMetricDescriptorsArgs,
  GetMetricDescriptorsResult
} from './protos';
import {TimeSpan} from './time';
import './protobuf-light';

declare var protobuf: any;

export interface LoadingTracker {
  beginLoading(): void;
  endLoading(): void;
}

export class NullLoadingTracker implements LoadingTracker {
  beginLoading(): void {}
  endLoading(): void {}
}

const wireToJsType = {
  1: 'double',
  2: 'float',
  5: "int32",
  13: "uint32",
  17: "sint32",
  7: "fixed32",
  15: "sfixed32",
  3: "int64",
  4: "uint64",
  18: "sint64",
  6: "fixed64",
  16: "sfixed64",
  9: "string",
  8: "bool",
  12: "bytes",
  11: Object // TYPE_MESSAGE
}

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

  constructor(tracker?: LoadingTracker) {
    this.loadingTracker = tracker ? tracker : new NullLoadingTracker();
  }

  /**
   * Push trace data into the engine. The engine is supposed to automatically
   * figure out the type of the trace (JSON vs Protobuf).
   */
  abstract parse(data: Uint8Array): Promise<void>;

  /**
   * Notify the engine no more data is coming.
   */
  abstract notifyEof(): void;

  /**
   * Resets the trace processor state by destroying any table/views created by
   * the UI after loading.
   */
  abstract restoreInitialTables(): void;

  /*
   * Performs a SQL query and retruns a proto-encoded RawQueryResult object.
   */
  abstract rawQuery(rawQueryArgs: Uint8Array): Promise<Uint8Array>;

  /*
   * Performs computation of metrics and returns a proto-encoded TraceMetrics
   * object.
   */
  abstract rawComputeMetric(computeMetricArgs: Uint8Array): Promise<Uint8Array>;

  /*
   * TODO: Comment.
   */
  abstract rawGetMetricDescriptors(getMetricArgs: Uint8Array): Promise<Uint8Array>;


  /**
   * Shorthand for sending a SQL query to the engine.
   * Deals with {,un}marshalling of request/response args.
   */
  async query(sqlQuery: string, userQuery = false): Promise<RawQueryResult> {
    this.loadingTracker.beginLoading();
    try {
      const args = new RawQueryArgs();
      args.sqlQuery = sqlQuery;
      args.timeQueuedNs = Math.floor(performance.now() * 1e6);
      const argsEncoded = RawQueryArgs.encode(args).finish();
      const respEncoded = await this.rawQuery(argsEncoded);
      const result = RawQueryResult.decode(respEncoded);
      if (!result.error || userQuery) return result;
      // Query failed, throw an error since it was not a user query
      throw new Error(`Query error "${sqlQuery}": ${result.error}`);
    } finally {
      this.loadingTracker.endLoading();
    }
  }

  /**
   * Shorthand for sending a compute metrics request to the engine.
   * Deals with {,un}marshalling of request/response args.
   */
  async computeMetric(metrics: string[]): Promise<ComputeMetricResult> {
    const args = new ComputeMetricArgs();
    args.metricNames = metrics;
    const argsEncoded = ComputeMetricArgs.encode(args).finish();
    const respEncoded = await this.rawComputeMetric(argsEncoded);
    return ComputeMetricResult.decode(respEncoded);
  }

  consumeDescriptors(descs: GetMetricDescriptorsResult): protobuf.Namespace {
    const root = new protobuf.Root();
    for (const desc of descs.protoDescriptor) {
      const name = desc.name;
      if (!name) throw Error('Received descriptor with empty name!');
      // We want fully qualified names.
      if (name[0] !== '.') throw Error('Descriptor name must start with "."');
      const pieces = name.substring(1).split('.');
      let curr_namespace: any = root;
      while (pieces.length > 1) {
        const curr_piece = pieces.shift()!;
        let next_namespace = curr_namespace.lookup(curr_piece);
        if (!next_namespace) {
          next_namespace = new protobuf.Namespace(curr_piece)
          curr_namespace.add(next_namespace)
        }
        curr_namespace = next_namespace;
      }
      const msg_desc = new protobuf.Type(pieces.shift());
      curr_namespace.add(msg_desc);
      if (!desc.field) continue;
      for (const field of desc.field) {
        const {name, number, type, typeName, label} = field;
        if (!name) throw Error("Received field with empty name");
        if (!number) throw Error("Received field with empty number");
        if (!label) throw Error("Received field with empty label");
        // TODO: Fix
        const rule = label === 3 ? "repeated" : "optional";
        // TODO: Fix
        if (!typeName) {
          if (!type) throw new Error("type and typeName cannot both be empty");
          if (type === 11 /* MESSAGE */) {
            throw new Error("type cannot be TYPE_MESSAGE when typeName is empty");
          }
          const jsType = (wireToJsType as any)[type];  // Fix.
          msg_desc.add(new protobuf.Field(name, number, jsType, rule));
        } else {
          msg_desc.add(new protobuf.Field(name, number, typeName, rule));
        }
      }
    }

    return root;
  }

  async getMetricDescriptors(): Promise<GetMetricDescriptorsResult> {
    const args = new GetMetricDescriptorsArgs();
    const argsEncoded = GetMetricDescriptorsArgs.encode(args).finish();
    const respEncoded = await this.rawGetMetricDescriptors(argsEncoded);
    return GetMetricDescriptorsResult.decode(respEncoded);
  }

  async queryOneRow(query: string): Promise<number[]> {
    const result = await this.query(query);
    const res: number[] = [];
    if (result.numRecords === 0) return res;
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

  // TODO(hjd): When streaming must invalidate this somehow.
  async getCpus(): Promise<number[]> {
    if (!this._cpus) {
      const result =
          await this.query('select distinct(cpu) from sched order by cpu;');
      if (result.numRecords === 0) return [];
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
