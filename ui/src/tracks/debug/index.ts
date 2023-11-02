// Copyright (C) 2023 The Android Open Source Project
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

import {exists, sqlFriendlyUuid} from '../../base/utils';
import {num, record, runValidator, ValidatedType} from '../../base/validators';
import {
  CounterTrackColNames,
  DebugCounterTrackArgs,
  DebugSliceTrackArgs,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
  SliceTrackColNames,
  Store,
} from '../../public';

import {DebugCounterTrack} from './counter_track';
import {
  DebugTrackV2,
} from './slice_track';

export const DEBUG_SLICE_TRACK_URI = 'perfetto.DebugTracks#DebugSliceTrack';
export const DEBUG_COUNTER_TRACK_URI = 'perfetto.DebugTracks#DebugCounterTrack';

const pluginStateValidator = record({
  // Used for naming tracks when no name is passed. Uuids are too long.
  debugTrackCount: num(0),
});

type PluginState = ValidatedType<typeof pluginStateValidator>;

class DebugTrackPlugin implements Plugin {
  onActivate(_ctx: PluginContext): void {}

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const store = ctx.mountStore<PluginState>((init: unknown) => {
      return runValidator(pluginStateValidator, init).result;
    });

    ctx.registerTrack({
      uri: DEBUG_SLICE_TRACK_URI,
      track: ({trackKey}) => new DebugTrackV2(ctx.engine, trackKey),
    });

    ctx.registerTrack({
      uri: DEBUG_COUNTER_TRACK_URI,
      track: ({trackKey}) => new DebugCounterTrack(ctx.engine, trackKey),
    });

    ctx.registerCommand({
      id: 'perfetto.DebugTracks#AddDebugSliceTrack',
      name: 'Add debug slice track',
      callback: async (query?: string, trackArgs: DebugSliceTrackArgs = {}) => {
        if (!exists(query)) {
          query = prompt('Enter a query') ?? undefined;
          if (!exists(query)) {
            return;
          }
        }

        const {
          trackName,
          columnMapping = {},
          args = [],
        } = trackArgs;

        const {
          ts = 'ts',
          dur = 'dur',
          name = 'name',
        } = columnMapping;

        const sliceColumns = {ts, dur, name};
        const argColumns = args;

        return await addDebugSliceTrack(
            ctx,
            store,
            query,
            sliceColumns,
            trackName,
            argColumns,
            trackArgs.columns);
      },
    });

    ctx.registerCommand({
      id: 'perfetto.DebugTracks#AddDebugCounterTrack',
      name: 'Add debug counter track',
      callback:
          async (query?: string, trackArgs: DebugCounterTrackArgs = {}) => {
            if (!exists(query)) {
              query = prompt('Enter a query') ?? undefined;
              if (!exists(query)) {
                return;
              }
            }

            const {
              trackName,
              columnMapping = {},
            } = trackArgs;

            const {
              ts = 'ts',
              value = 'value',
            } = columnMapping;

            const sliceColumns = {ts, value};

            return await addDebugCounterTrack(
                ctx, store, query, sliceColumns, trackName);
          },
    });
  }
}

const ARG_PREFIX = '_arg';

// Add a simple debug slice track without the ability to rename any columns to
// deal with awkward joins.
async function addDebugSliceTrack(
    ctx: PluginContextTrace,
    store: Store<PluginState>,
    query: string,
    colMap: SliceTrackColNames,
    trackName: string|undefined,
    argColumns: string[],
    columns: string[]|undefined): Promise<string> {
  const tableUuid = sqlFriendlyUuid();
  const sqlTableName = `__debug_slice_${tableUuid}`;

  // If the view has clashing names (e.g. "name" coming from joining two
  // different tables, we will see names like "name_1", "name_2", but they won't
  // be addressable from the SQL. So we explicitly name them through a list of
  // columns passed to CTE.
  const dataColumns = columns !== undefined ? `(${columns.join(', ')})` : '';

  // TODO(stevegolton): Support removing this table when the track is closed.
  // TODO(stevegolton): We might want to (optionally) support renaming cols.
  const dur = colMap.dur === '0' ? 0 : colMap.dur;
  await ctx.engine.query(`
      create table ${sqlTableName} as
      with
        data${dataColumns} as (${query}),
        prepared_data as (
          select
            row_number() over () as id,
            ${colMap.ts} as ts,
            ifnull(cast(${dur} as int), -1) as dur,
            printf('%s', ${colMap.name}) as name
            ${argColumns.length > 0 ? ',' : ''}
            ${argColumns.map((c) => `${c} as ${ARG_PREFIX}${c}`).join(',\n')}
          from data
        )
      select
        *
      from prepared_data
      order by ts;`);

  // This count is used purely to generate a unique name when no name is passed.
  // We could possibly just use the query instead.
  const debugTrackCount = store.state.debugTrackCount;
  store.edit((draft) => {
    ++draft.debugTrackCount;
  });

  // Note: This purposely catches falsey values which include empty strings,
  // which is desirable in this case as we want to avoid blank track names.
  const displayName =
      trackName ? trackName.trim() : `Debug Track ${debugTrackCount}`;
  const params = {
    sqlTableName,
    columns: colMap,
  };

  // Add the track and pin it
  // TODO(stevegolton): Should we also set the primary sort key here?
  // i.e. PrimaryTrackSortKey.DEBUG_TRACK
  const trackKey =
      ctx.timeline.addTrack(DEBUG_SLICE_TRACK_URI, displayName, params);
  ctx.timeline.pinTrack(trackKey);

  return trackKey;
}

async function addDebugCounterTrack(
    ctx: PluginContextTrace,
    store: Store<PluginState>,
    query: string,
    colMap: CounterTrackColNames,
    trackName: string|undefined): Promise<string> {
  // To prepare displaying the provided data as a track, materialize it and
  // compute depths.
  const tableUuid = sqlFriendlyUuid();
  const sqlTableName = `__debug_slice_${tableUuid}`;

  // TODO(stevegolton): Support removing this table when the track is closed.
  await ctx.engine.query(`
      create table ${sqlTableName} as
      with data as (
        ${query}
      )
      select
        ${colMap.ts} as ts,
        ${colMap.value} as value
      from data
      order by ts;`);

  // This count is used purely to generate a unique name when no name is passed.
  // We could possibly just use the query instead.
  const debugTrackCount = store.state.debugTrackCount;
  store.edit((draft) => {
    ++draft.debugTrackCount;
  });

  // Note: This purposely catches falsey values which include empty strings,
  // which is desirable in this case as we want to avoid blank track names.
  const displayName =
      trackName ? trackName.trim() : `Debug Track ${debugTrackCount}`;
  const params = {
    sqlTableName,
    columns: colMap,
  };

  // Add the track and pin it
  // TODO(stevegolton): Should we also set the primary sort key here?
  // i.e. PrimaryTrackSortKey.DEBUG_TRACK
  const trackKey =
      ctx.timeline.addTrack(DEBUG_COUNTER_TRACK_URI, displayName, params);
  ctx.timeline.pinTrack(trackKey);

  return trackKey;
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.DebugTracks',
  plugin: DebugTrackPlugin,
};
