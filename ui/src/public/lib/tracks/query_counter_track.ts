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

import {createPerfettoTable} from '../../../trace_processor/sql_utils';
import {Trace} from '../../trace';
import {sqlNameSafe} from '../../../base/string_utils';
import {
  BaseCounterTrack,
  CounterOptions,
} from '../../../frontend/base_counter_track';

export interface QueryCounterTrackArgs {
  readonly trace: Trace;
  readonly uri: string;
  readonly data: SqlDataSource;
  readonly columns?: Partial<CounterColumns>;
  readonly options?: Partial<CounterOptions>;
}

export interface SqlDataSource {
  // SQL source selecting the necessary data.
  readonly sqlSource: string;

  // Optional: Rename columns from the query result.
  // If omitted, original column names from the query are used instead.
  // The caller is responsible for ensuring that the number of items in this
  // list matches the number of columns returned by sqlSource.
  readonly columns?: string[];
}

export interface CounterColumns {
  readonly ts: string;
  readonly value: string;
}

// Creates a track based on a query
export async function createQueryCounterTrack(config: QueryCounterTrackArgs) {
  const tableName = `__slice_track_${sqlNameSafe(config.uri)}`;
  await createPerfettoTable(
    config.trace.engine,
    tableName,
    createTableQuery(config.data, config.columns),
  );
  return new SqlTableCounterTrack(
    config.trace,
    config.uri,
    tableName,
    config.options,
  );
}

function createTableQuery(
  data: SqlDataSource,
  columnMapping: Partial<CounterColumns> = {},
) {
  const {ts = 'ts', value = 'value'} = columnMapping;
  return `
    with data as (
      ${data.sqlSource}
    )
    select
      ${ts} as ts,
      ${value} as value
    from data
    order by ts
  `;
}

class SqlTableCounterTrack extends BaseCounterTrack {
  constructor(
    trace: Trace,
    uri: string,
    private readonly sqlTableName: string,
    options?: Partial<CounterOptions>,
  ) {
    super({
      trace,
      uri,
      options,
    });
    this.sqlTableName = `__simple_counter_${sqlNameSafe(uri)}`;
  }

  getSqlSource(): string {
    return `select * from ${this.sqlTableName}`;
  }
}
