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

import protos from '../../../protos';
// import {getOrCreate} from '../../../base/utils';

export const DEFAULT_BUFFER = 'default';

export class TraceConfigBuilder {
  readonly buffers = new Map<string, BufferConfig>();
  readonly dataSources = new Array<DataSource>();

  // getBuffer(id: string = DEFAULT_BUFFER): BufferConfig {
  //   return getOrCreate(this.buffers, id, () => ({}));
  // }

  addDataSource(ds: DataSource) {
    this.dataSources.push(ds);
  }
}

export interface DataSource {
  config : protos.IDataSourceConfig;
  sortOrder ?: number;
}

export interface BufferConfig {
  sizeKb: number;
  mode: 'DISCARD' | 'RING_BUFFER';
}
