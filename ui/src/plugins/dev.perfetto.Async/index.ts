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

import {Trace} from '../../public/trace';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {NUM, NUM_NULL, STR} from '../../trace_processor/query_result';
import {GroupNode, TrackNode} from '../../public/workspace';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../frontend/simple_slice_track';
import {assertExists} from '../../base/logging';
import {createPerfettoTable, createView} from '../../trace_processor/sql_utils';
import {
  BASE_ROW,
  BaseSliceTrack,
  OnSliceClickArgs,
} from '../../frontend/base_slice_track';
import {Slice} from '../../public/track';
import {
  SLICE_LAYOUT_FLAT_DEFAULTS,
  SliceLayout,
} from '../../frontend/slice_layout';
import {NewTrackArgs} from '../../frontend/track';
import {translateState} from '../../trace_processor/sql_utils/thread_state';
import {UNEXPECTED_PINK, colorForState, getColorForSlice} from '../../core/colorizer';
import {LegacySelection} from '../../public/selection';
import {DebugSliceDetailsTab} from '../../frontend/debug_tracks/details_tab';
import {globals} from '../../frontend/globals';
import {CustomSqlDetailsPanelConfig} from '../../frontend/tracks/custom_sql_table_slice_track';

class Async implements PerfettoPlugin {
  async onTraceLoad(ctx: Trace): Promise<void> {
    let workspace = 1;
    ctx.commands.registerCommand({
      id: 'dev.perfetto.Async#AssyncifyProcess',
      name: 'Asyncify trace',
      callback: () => {
        addAddWorkspaceForCurrentSelection(ctx, workspace++);
      },
    });
  }
}

async function addAddWorkspaceForCurrentSelection(ctx: Trace, idx: number) {
  const workspace = ctx.workspaces.createEmptyWorkspace(`Asyncify ${idx}`);
  await createPerfettoTable(
    ctx.engine,
    `__viz_coroutine_raw_slices_${idx}`,
    `
      with x as not materialized (
        select
          child.id,
          child.ts,
          child.dur,
          child.track_id as trackId,
          child.parent_id as parentId,
          child.name,
          tt.utid,
          replace(str_split(child.name, ';', 2), 'c=', '') as coroutineId,
          replace(str_split(child.name, ';', 3), 'p=', '') as coroutineParentId,
          str_split(
            str_split(str_split(child.name, ';', 0), ':', 2), '^', 0
          ) as coroutineExplicitName,
          str_split(child.name, '^', 0) as coroutineImplicitName
        from slice parent
        join slice child on child.parent_id = parent.id
        join thread_track tt on parent.track_id = tt.id
        where parent.name glob 'android.os.Handler: kotlinx.coroutines*'
      )
      select
        id,
        ts,
        dur,
        trackId,
        parentId,
        utid,
        cast(coroutineId as int) as coroutineId,
        cast(coroutineParentId as int) as coroutineParentId,
        ifnull(
          iif(coroutineExplicitName = '', null, coroutineExplicitName),
          coroutineImplicitName
        ) as coroutineName
      from x
    `,
  );
  await createPerfettoTable(
    ctx.engine,
    `__viz_couroutines_${idx}`,
    `
      with x as (
        select
          coroutineId,
          coroutineParentId,
          coroutineName,
          min(ts) as ts,
          max(ts + dur) as tsEnd
        from __viz_coroutine_raw_slices_${idx}
        group by coroutineId
      )
      select
        t.coroutineId,
        p.coroutineId as coroutineParentId,
        t.coroutineName,
        t.ts,
        t.tsEnd
      from x t
      left join x p on t.coroutineParentId = p.coroutineId
      order by t.coroutineId
    `,
  );
  await ctx.engine.query('include perfetto module graphs.scan;');
  await createPerfettoTable(
    ctx.engine,
    `__viz_coroutine_nodes_${idx}`,
    `
      select coroutineId, id, parentId, isFirstInStackAtDepth, depth
      from _graph_scan!(
        (
          select parent_id as source_node_id, id as dest_node_id
          from slice
          where parent_id is not null
        ),
        (
          select
            c.id,
            c.coroutineId,
            c.id as parentId,
            true as isFirstInStackAtDepth,
            0 as depth
          from __viz_coroutine_raw_slices_${idx} c
        ),
        (coroutineId, parentId, isFirstInStackAtDepth, depth),
        (
          select
            t.id,
            t.coroutineId,
            t.id as parentId,
            t.isFirstInStackAtDepth
              and ((min(t.id) over (partition by t.parentId)) = t.id) as isFirstInStackAtDepth,
            t.depth + 1 as depth
          from $table t
        )
      )
    `,
  );
  await createPerfettoTable(
    ctx.engine,
    `__viz_coroutine_slices_${idx}`,
    `
      with x as (
        select
          n.coroutineId,
          n.id,
          n.depth,
          sum(not isFirstInStackAtDepth) over (
            partition by n.coroutineId, n.depth
            rows between unbounded preceding and current row
          ) as grping
        from __viz_coroutine_nodes_${idx} n
      ), y as (
        select
          x.coroutineId,
          min(x.id) as start_id,
          max(x.id) as end_id
        from x
        group by x.coroutineId, x.depth, x.grping
      )
      select y.coroutineId, y.start_id, s.ts, e.ts + e.dur - s.ts as dur, s.name
      from y
      join slice s on y.start_id = s.id
      join slice e on y.end_id = e.id
    `,
  );
  await ctx.engine.query('include perfetto module intervals.intersect;');
  await createPerfettoTable(
    ctx.engine,
    `__viz_coroutine_state_inner_${idx}`,
    `
      select
        coroutineId,
        ts + dur as ts,
        ifnull(lead(ts) over (partition by coroutineId) - ts - dur, -1) as dur,
        'Suspended' as name
      from __viz_coroutine_raw_slices_${idx}
      union all
      select
        rs.coroutineId,
        ii.ts,
        ii.dur,
        ts.state as name
      from _interval_intersect!(
        (
          __viz_coroutine_raw_slices_${idx},
          (select id, ts, dur, utid from thread_state where dur > 0)
        ),
        (utid)
      ) ii
      join __viz_coroutine_raw_slices_${idx} rs on ii.id_0 = rs.id
      join thread_state ts on ii.id_1 = ts.id
      order by ts
    `,
  );
  await createView(
    ctx.engine,
    `__viz_coroutine_state_${idx}`,
    `select *, _auto_id as id from __viz_coroutine_state_inner_${idx}`,
  );

  const res = await ctx.engine.query(`
    include perfetto module graphs.search;

    select t.*
    from graph_reachable_bfs!(
      (
        select
          p._auto_id as source_node_id,
          t._auto_id as dest_node_id
        from __viz_couroutines_${idx} t
        join __viz_couroutines_${idx} p on t.coroutineParentId = p.coroutineId
      ),
      (
        select _auto_id as node_id
        from __viz_couroutines_${idx}
        where coroutineParentId is null
      )
    ) d
    cross join __viz_couroutines_${idx} t on d.node_id = t._auto_id
  `);
  const it = res.iter({
    coroutineId: NUM,
    coroutineParentId: NUM_NULL,
    coroutineName: STR,
  });
  const idToNode = new Map<number, GroupNode>();
  for (; it.valid(); it.next()) {
    const config: SimpleSliceTrackConfig = {
      data: {
        sqlSource: `
          select ts, dur, name
          from __viz_coroutine_slices_${idx}
          where coroutineId = ${it.coroutineId}
        `,
        columns: ['ts', 'dur', 'name'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: [],
    };
    const uri = `dev.perfetto.Async#${it.coroutineId}`;
    ctx.tracks.registerTrack({
      uri,
      title: it.coroutineName,
      track: new SimpleSliceTrack(ctx.engine, {trackUri: uri}, config),
    });
    const stateUri = `dev.perfetto.Async#state${it.coroutineId}`;
    ctx.tracks.registerTrack({
      uri: stateUri,
      title: it.coroutineName,
      track: new AsyncStateTrack(
        {uri: stateUri, engine: ctx.engine},
        idx,
        it.coroutineId,
      ),
    });

    const {coroutineId, coroutineParentId, coroutineName} = it;
    const parent =
      coroutineParentId === null
        ? workspace
        : assertExists(idToNode.get(coroutineParentId));
    const child = new GroupNode();
    child.displayName = coroutineName;
    child.expand();
    child.appendChild(new TrackNode(stateUri, 'Coroutine State'));
    child.appendChild(new TrackNode(uri, 'Coroutine Slices'));
    parent.appendChild(child);
    idToNode.set(coroutineId, child);
  }
  ctx.workspaces.switchWorkspace(workspace);
}

export const COROUTINE_STATE_ROW = {
  ...BASE_ROW,
  state: STR,
};

export type CoroutineStateRow = typeof COROUTINE_STATE_ROW;

export class AsyncStateTrack extends BaseSliceTrack<Slice, CoroutineStateRow> {
  protected sliceLayout: SliceLayout = {...SLICE_LAYOUT_FLAT_DEFAULTS};

  constructor(
    args: NewTrackArgs,
    private idx: number,
    private coroutineId: number,
  ) {
    super(args);
  }

  getRowSpec(): CoroutineStateRow {
    return COROUTINE_STATE_ROW;
  }

  getSqlSource(): string {
    return `
      select id, ts, dur, name as state
      from __viz_coroutine_state_${this.idx}
      where coroutineId = ${this.coroutineId}
    `;
  }

  rowToSlice(row: CoroutineStateRow): Slice {
    const baseSlice = this.rowToSliceBase(row);
    if (row.state === 'Suspended') {
      return {
        ...baseSlice,
        title: row.state,
        colorScheme: colorForState('Sleeping'),
      };
    }
    if (row.state === 'S') {
      return {
        ...baseSlice,
        title: translateState(row.state),
        colorScheme: UNEXPECTED_PINK,
      };
    }
    const title = translateState(row.state);
    return {...baseSlice, title, colorScheme: colorForState(title)};
  }

  onUpdatedSlices(slices: Slice[]) {
    for (const slice of slices) {
      slice.isHighlighted = slice === this.hoveredSlice;
    }
  }

  isSelectionHandled(selection: LegacySelection) {
    if (selection.kind !== 'GENERIC_SLICE') {
      return false;
    }
    return selection.trackUri === this.uri;
  }

  onSliceClick(args: OnSliceClickArgs<Slice>) {
    const detailsPanelConfig = this.getDetailsPanel();
    if (detailsPanelConfig === undefined) {
      return;
    }
    globals.selectionManager.setGenericSlice({
      id: args.slice.id,
      sqlTableName: `__viz_coroutine_state_${this.idx}`,
      start: args.slice.ts,
      duration: args.slice.dur,
      trackUri: this.uri,
      detailsPanelConfig: {
        kind: detailsPanelConfig.kind,
        config: detailsPanelConfig.config,
      },
    });
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    // We currently borrow the debug slice details tab.
    // TODO: Don't do this!
    return {
      kind: DebugSliceDetailsTab.kind,
      config: {
        sqlTableName: `__viz_coroutine_state_${this.idx}`,
        title: 'Debug Slice',
      },
    };
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.Async',
  plugin: Async,
};
