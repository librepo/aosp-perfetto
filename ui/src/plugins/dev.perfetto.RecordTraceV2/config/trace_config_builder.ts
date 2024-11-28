// Copyright (C) 2024 The Android Open Source Project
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

import {assertExists} from '../../../base/logging';
import {getOrCreate} from '../../../base/utils';
import protos from '../../../protos';

export const FTRACE_DS = 'linux.ftrace';
export type RecordMode = 'STOP_WHEN_FULL' | 'RING_BUFFER' | 'LONG_TRACE';
export type BufferMode = 'DISCARD' | 'RING_BUFFER';

const DEFAULT_BUFFER = 'default';

export class TraceConfigBuilder {
  readonly buffers = new Map<string, BufferConfig>();
  readonly dataSources = new Map<string, DataSource>();
  mode: RecordMode = 'STOP_WHEN_FULL';
  durationMs = 10000;
  maxFileSizeMb = 500;
  fileWritePeriodMs = 2500;

  constructor() {
    this.buffers.set(DEFAULT_BUFFER, {sizeMb: 64});
  }

  get defaultBuffer(): BufferConfig {
    return assertExists(this.buffers.get(DEFAULT_BUFFER));
  }

  // It has get-or-create semantics.
  addDataSource(name: string): protos.IDataSourceConfig {
    return getOrCreate(this.dataSources, name, () => ({
      config: {name},
    })).config;
  }

  getDataSource(name: string): protos.IDataSourceConfig | undefined {
    return this.dataSources.get(name)?.config;
  }

  hasDataSource(name: string) {
    return this.dataSources.has(name);
  }

  addFtraceEvents(ftraceEvents: string[]) {
    const cfg = this.addDataSource('linux.ftrace');
    cfg.ftraceConfig ??= {};
    cfg.ftraceConfig.ftraceEvents ??= [];
    cfg.ftraceConfig.ftraceEvents.push(...ftraceEvents);
  }

  hasFtraceEvents(ftraceEvents: string[]) {
    const enabledEvents =
      this.getDataSource(FTRACE_DS)?.ftraceConfig?.ftraceEvents ?? [];
    return ftraceEvents.every((evt) => enabledEvents.includes(evt));
  }

  toTraceConfig(): protos.TraceConfig {
    const traceCfg = new protos.TraceConfig();
    traceCfg.durationMs = this.durationMs;
    if (this.mode === 'LONG_TRACE') {
      traceCfg.writeIntoFile = true;
      traceCfg.fileWritePeriodMs = this.fileWritePeriodMs;
      traceCfg.maxFileSizeBytes = this.maxFileSizeMb * 1_000_000;
    }
    for (const buf of this.buffers.values()) {
      const fillPolicy =
        buf.mode === 'DISCARD' ||
        (buf.mode === undefined && this.mode === 'STOP_WHEN_FULL')
          ? protos.TraceConfig.BufferConfig.FillPolicy.DISCARD
          : protos.TraceConfig.BufferConfig.FillPolicy.RING_BUFFER;
      traceCfg.buffers.push({sizeKb: buf.sizeMb * 1024, fillPolicy});
    }
    for (const ds of this.dataSources.values()) {
      traceCfg.dataSources.push({config: ds.config});
    }
    return traceCfg;
  }
}

export interface DataSource {
  config: protos.IDataSourceConfig;
  sortOrder?: number;
}

export interface BufferConfig {
  sizeMb: number;
  // If omitted infers from the config-wide mode.
  mode?: BufferMode;
}
