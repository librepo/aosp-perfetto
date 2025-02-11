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

import {
  createPerfettoTable,
  sqlValueToReadableString,
  sqlValueToSqliteString,
} from '../../trace_processor/sql_utils';
import {TrackNode} from '../../public/workspace';
import {Trace} from '../../public/trace';
import {SliceColumnMapping, SqlDataSource} from './query_slice_track';
import {
  CounterColumnMapping,
  createQueryCounterTrack,
  SqlTableCounterTrack,
} from './query_counter_track';
import {Engine} from '../../trace_processor/engine';
import {DatasetSliceTrack} from './dataset_slice_track';
import {SourceDataset} from '../../trace_processor/dataset';
import {LONG, NUM, STR} from '../../trace_processor/query_result';
import {
  ARG_PREFIX,
  DebugSliceTrackDetailsPanel,
} from './debug_slice_track_details_panel';
import {exists} from '../../base/utils';

let trackCounter = 0; // For reproducible ids.

function getUniqueTrackCounter() {
  return trackCounter++;
}

export interface DebugSliceTrackArgs {
  readonly trace: Trace;
  readonly data: SqlDataSource;
  readonly title?: string;
  readonly columns?: Partial<SliceColumnMapping>;
  readonly argColumns?: string[];
}

/**
 * Adds a new debug slice track to the workspace.
 *
 *
 * A debug slice track is a track based on a query which is:
 * - Based on a query.
 * - Uses automatic slice layout.
 * - Automatically added to the top of the current workspace.
 * - Pinned.
 * - Has a close button.
 *
 * @param args - Args to pass to the trace.
 * @param args.trace - The trace to use.
 * @param args.data.sqlSource - Query to run.
 * @param args.data.columns - Optional: Override columns.
 * @param args.title - Optional: title for the track.
 * @param args.columns - Optional: The columns names to use for the various
 * essential column names.
 * @param args.argColumns - Optional: A list of columns which are passed to the
 * details panel.
 */
export async function addDebugSliceTrack(args: DebugSliceTrackArgs) {
  const trace = args.trace;
  const cnt = getUniqueTrackCounter();
  const uri = `debug.track${cnt}`;
  const title = args.title?.trim() || `Debug Slice Track ${cnt}`;
  const tableName = `__debug_track_${cnt}`;

  await createTableForSliceTrack(
    args.trace.engine,
    tableName,
    args.data,
    args.columns,
    args.argColumns,
  );

  trace.tracks.registerTrack({
    uri,
    title,
    track: new DatasetSliceTrack({
      trace: args.trace,
      uri,
      dataset: new SourceDataset({
        schema: {
          id: NUM,
          ts: LONG,
          dur: LONG,
          name: STR,
        },
        src: tableName,
      }),
      detailsPanel: (row) => {
        return new DebugSliceTrackDetailsPanel(args.trace, tableName, row.id);
      },
    }),
  });

  const trackNode = new TrackNode({uri, title, removable: true});
  trace.workspace.pinnedTracksNode.addChildLast(trackNode);
}

export async function addDebugSliceTracksWithPivot(
  args: DebugSliceTrackArgs & {
    readonly pivotOn: string;
  },
) {
  const trace = args.trace;
  const pivotColumn = args.pivotOn;
  const tableName = `__debug_track_${getUniqueTrackCounter()}`;
  const titleRoot = args.title?.trim() ?? 'Pivot Track';

  await createTableForSliceTrack(
    args.trace.engine,
    tableName,
    args.data,
    args.columns,
    args.argColumns,
    pivotColumn,
  );

  const result = await trace.engine.query(`
    SELECT DISTINCT pivot
    FROM ${tableName}
    ORDER BY pivot
  `);

  for (const iter = result.iter({}); iter.valid(); iter.next()) {
    const uri = `debug.track${getUniqueTrackCounter()}`;
    const pivotValue = iter.get('pivot');
    const title = `${titleRoot}: ${sqlValueToReadableString(pivotValue)}`;

    trace.tracks.registerTrack({
      uri,
      title,
      track: new DatasetSliceTrack({
        trace: args.trace,
        uri,
        dataset: new SourceDataset({
          schema: {
            id: NUM,
            ts: LONG,
            dur: LONG,
            name: STR,
          },
          src: tableName,
          filter: {
            col: 'pivot',
            eq: pivotValue,
          },
        }),
        detailsPanel: (row) => {
          return new DebugSliceTrackDetailsPanel(args.trace, tableName, row.id);
        },
      }),
    });

    const trackNode = new TrackNode({uri, title, removable: true});
    trace.workspace.pinnedTracksNode.addChildLast(trackNode);
  }
}

export interface DebugCounterTrackArgs {
  readonly trace: Trace;
  readonly data: SqlDataSource;
  readonly title?: string;
  readonly columns?: Partial<CounterColumnMapping>;
}

/**
 * Adds a new debug counter track to the workspace.
 *
 * See {@link createQueryCounterTrack} for details about the configuration args.
 *
 * A debug counter track is a track based on a query which is:
 * - Based on a query.
 * - Automatically added to the top of the current workspace.
 * - Pinned.
 * - Has a close button.
 */
export async function addDebugCounterTrack(args: DebugCounterTrackArgs) {
  const trace = args.trace;
  const cnt = getUniqueTrackCounter();
  const uri = `debug.track${cnt}`;
  const title = args.title?.trim() || `Debug Track ${cnt}`;
  const tableName = `__debug_track_${cnt}`;

  await createTableForCounterTrack(
    args.trace.engine,
    tableName,
    args.data,
    args.columns,
  );

  trace.tracks.registerTrack({
    uri,
    title,
    track: new SqlTableCounterTrack(args.trace, uri, tableName),
  });

  const trackNode = new TrackNode({uri, title, removable: true});
  trace.workspace.pinnedTracksNode.addChildLast(trackNode);
}

export async function addDebugCounterTracksWithPivot(
  args: DebugCounterTrackArgs & {readonly pivotOn: string},
) {
  const trace = args.trace;
  const cnt = getUniqueTrackCounter();
  const titleRoot = args.title?.trim() || `Debug Track ${cnt}`;
  const tableName = `__debug_track_${cnt}`;
  const pivotColumn = args.pivotOn;

  await createTableForCounterTrack(
    args.trace.engine,
    tableName,
    args.data,
    args.columns,
    pivotColumn,
  );

  const result = await trace.engine.query(`
    SELECT DISTINCT pivot
    FROM ${tableName}
    ORDER BY pivot
  `);

  for (const iter = result.iter({}); iter.valid(); iter.next()) {
    const uri = `debug.track${getUniqueTrackCounter()}`;
    const pivotValue = iter.get('pivot');
    const title = `${titleRoot}: ${sqlValueToReadableString(pivotValue)}`;

    trace.tracks.registerTrack({
      uri,
      title: titleRoot,
      track: new SqlTableCounterTrack(
        args.trace,
        uri,
        `
          SELECT *
          FROM ${tableName}
          WHERE pivot = ${sqlValueToSqliteString(pivotValue)}
        `,
      ),
    });

    const trackNode = new TrackNode({uri, title, removable: true});
    trace.workspace.pinnedTracksNode.addChildLast(trackNode);
  }
}

async function createTableForSliceTrack(
  engine: Engine,
  tableName: string,
  data: SqlDataSource,
  columns: Partial<SliceColumnMapping> = {},
  argColumns?: string[],
  pivotCol?: string,
) {
  const {ts = 'ts', dur = 'dur', name = 'name'} = columns;

  // If the view has clashing names (e.g. "name" coming from joining two
  // different tables, we will see names like "name_1", "name_2", but they
  // won't be addressable from the SQL. So we explicitly name them through a
  // list of columns passed to CTE.
  const dataColumns =
    data.columns !== undefined ? `(${data.columns.join(', ')})` : '';

  const cols = [
    `${ts} as ts`,
    `ifnull(cast(${dur} as int), -1) as dur`,
    `printf('%s', ${name}) as name`,
    argColumns && argColumns.map((c) => `${c} as ${ARG_PREFIX}${c}`),
    pivotCol && `${pivotCol} as pivot`,
  ]
    .filter(exists) // Remove undefined values
    .flat() // Convert to flattened list
    .join(',');

  const query = `
    with data${dataColumns} as (
      ${data.sqlSource}
    ),
    prepared_data as (
      select ${cols}
      from data
    )
    select
      row_number() over (order by ts) as id,
      *
    from prepared_data
    order by ts
  `;

  return await createPerfettoTable(engine, tableName, query);
}

async function createTableForCounterTrack(
  engine: Engine,
  tableName: string,
  data: SqlDataSource,
  columnMapping: Partial<CounterColumnMapping> = {},
  pivotCol?: string,
) {
  const {ts = 'ts', value = 'value'} = columnMapping;
  const cols = [
    `${ts} as ts`,
    `${value} as value`,
    pivotCol && `${pivotCol} as pivot`,
  ]
    .filter(exists) // Remove undefined values
    .flat() // Convert to flattened list
    .join(',');

  const query = `
    with data as (
      ${data.sqlSource}
    )
    select ${cols}
    from data
    order by ts
  `;

  return await createPerfettoTable(engine, tableName, query);
}
