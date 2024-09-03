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

import {assertExists} from '../../base/logging';
import {globals} from '../../frontend/globals';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../frontend/simple_slice_track';
import {
  NUM,
  NUM_NULL,
  PerfettoPlugin,
  PluginContextTrace,
  PluginDescriptor,
  STR,
} from '../../public';
import {addDebugSliceTrack} from '../../public';
import {GroupNode, TrackNode, Workspace} from '../../public/workspace';

class AndroidClientServer implements PerfettoPlugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const workspace = new Workspace('Android: Client Server');

    await ctx.engine.query(`
      include perfetto module android.binder;
      include perfetto module graphs.search;

      create or replace perfetto table __sync_binder_children as
      -- Servers (i.e. binder reply)
      select
        server_upid as upid,
        server_process as process_name,
        binder_reply_id as id,
        binder_txn_id as parent_id,
        ifnull(aidl_name, '[Unknown]') as name,
        server_ts as ts,
        server_dur as dur
      from android_binder_txns
      where is_sync
      union all
      -- Nested client (i.e. binder transactions under binder replies)
      select
        req.client_upid as upid,
        req.client_process as process_name,
        req.binder_txn_id as id,
        reply.binder_reply_id as parent_id,
        ifnull(req_parent.name, '[Unknown]') as name,
        req.client_ts as ts,
        req.client_dur as dur
      from android_binder_txns reply
      join descendant_slice(reply.binder_reply_id) desc
      join android_binder_txns req on desc.id = req.binder_txn_id
      join slice as req_slice on req.binder_txn_id = req_slice.id
      left join slice req_parent on req_slice.parent_id = req_parent.id
      where reply.is_sync
      order by id;

      -- Root clients (i.e. binder transactions without ancestor binder reply)
      create or replace perfetto table __sync_binder_roots as
      select binder_txn_id as id from android_binder_txns where is_sync
      except
      select id from __sync_binder_children;

      create or replace perfetto table __sync_binder_forest as
      select
        root_txn.client_upid as upid,
        root_txn.client_process as process_name,
        root.id,
        null as parent_id,
        'Root Binder Call' as name,
        root_txn.client_ts as ts,
        root_txn.client_dur as dur,
        false as is_leaf
      from __sync_binder_roots root
      join android_binder_txns as root_txn on root.id = root_txn.binder_txn_id
      union all
      select
        p.*,
        ifnull(
          (
            select 0
            from __sync_binder_children c
            where c.parent_id = p.id
            limit 1
          ),
          1
        ) as is_leaf
      from __sync_binder_children p
      order by id;
    `);

    const groups = await ctx.engine.query(`
      select distinct upid, ifnull(process_name, 'Process ' || upid) as process_name
      from __sync_binder_roots
      join __sync_binder_forest using (id)
    `);
    const groupsIt = groups.iter({
      upid: NUM,
      process_name: STR,
    });
    const map = new Map<number, GroupNode>();
    for (; groupsIt.valid(); groupsIt.next()) {
      const group = new GroupNode(groupsIt.process_name);
      map.set(groupsIt.upid, group);
      workspace.addChild(group);
    }

    const res = await ctx.engine.query(`
      select upid, id, parent_id, name, is_leaf
      from __sync_binder_forest
    `);
    const it = res.iter({
      upid: NUM,
      id: NUM,
      parent_id: NUM_NULL,
      is_leaf: NUM,
      name: STR,
    });
    const binderIdToGroup = new Map<number, GroupNode>();
    for (; it.valid(); it.next()) {
      const config: SimpleSliceTrackConfig = {
        data: {
          sqlSource: `
            select ts, dur, name
            from __sync_binder_forest
            where id = ${it.id}
          `,
          columns: ['ts', 'dur', 'name'],
        },
        columns: {ts: 'ts', dur: 'dur', name: 'name'},
        argColumns: [],
      };
      const uri = `dev.perfetto.AndroidClientServer#${it.id}`;
      ctx.registerTrack({
        uri,
        title: it.name,
        track: new SimpleSliceTrack(ctx.engine, {trackUri: uri}, config),
      });
      const group = assertExists(
        it.parent_id ? binderIdToGroup.get(it.parent_id) : map.get(it.upid),
      );
      if (it.is_leaf) {
        group.addChild(new TrackNode(uri, it.name));
      } else {
        const child = new GroupNode(it.name);
        child.headerTrackUri = uri;
        if (it.parent_id) {
          child.expand();
        }
        group.addChild(child);
        binderIdToGroup.set(it.id, child);
      }
    }
    globals.workspaces.push(workspace);

    ctx.registerCommand({
      id: 'dev.perfetto.AndroidClientServer#FullTraceBreakdown',
      name: 'Switch To Workspace: Android Client Server',
      callback: async () => {
        const workspace = globals.workspaces.find(
          (ws) => ws.displayName === 'Android: Client Server',
        );
        globals.switchWorkspace(assertExists(workspace));
      },
    });

    ctx.registerCommand({
      id: 'dev.perfetto.AndroidClientServer#ThreadRuntimeIPC',
      name: 'Show dependencies in client server model',
      callback: async (sliceId) => {
        if (sliceId === undefined) {
          sliceId = prompt('Enter a slice id', '');
          if (sliceId === null) return;
        }
        await ctx.engine.query(`
          include perfetto module android.binder;
          include perfetto module graphs.search;

          create or replace perfetto table __binder_for_slice_${sliceId} as
          with s as materialized (
            select slice.id, ts, ts + dur as ts_end, dur, upid
            from thread_slice slice
            where slice.id = ${sliceId}
          ),
          child_binder_txns_for_slice as materialized (
            select
              (select id from s) as source_node_id,
              binder_txn_id as dest_node_id
            from descendant_slice((select id from s)) as desc
            join android_binder_txns txns on desc.id = txns.binder_txn_id
          ),
          binder_txns_in_slice_intervals as materialized (
            select
              binder_txn_id as source_node_id,
              binder_reply_id as dest_node_id
            from android_binder_txns
            where client_ts > (select ts from s)
              and client_ts < (select ts + dur from s)
          ),
          nested_binder_txns_in_slice_interval as materialized (
            select
              parent.binder_reply_id as source_node_id,
              child.binder_txn_id as dest_node_id
            from android_binder_txns parent
            join descendant_slice(parent.binder_reply_id) desc
            join android_binder_txns child on desc.id = child.binder_txn_id
            where parent.server_ts > (select ts from s)
              and parent.server_ts < (select ts + dur from s)
          ),
          all_binder_txns_considered as materialized (
            select * from child_binder_txns_for_slice
            union
            select * from binder_txns_in_slice_intervals
            union
            select * from nested_binder_txns_in_slice_interval
          )
          select
            dfs.node_id as id,
            coalesce(client.client_ts, server.client_ts, slice.ts) as ts,
            coalesce(client.client_dur, server.client_dur, slice.dur) as dur,
            coalesce(
              client.aidl_name,
              server.aidl_name,
              iif(
                server.binder_reply_id is not null,
                coalesce(
                  server.server_process,
                  server.server_thread,
                  'Unknown server'
                ),
                slice.name
              )
            ) name,
            coalesce(
              client.client_utid,
              server.server_utid,
              thread_track.utid
            ) as utid,
            case
              when client.binder_txn_id is not null then 'client'
              when server.binder_reply_id is not null then 'server'
              else 'slice'
            end as slice_type,
            coalesce(client.is_sync, server.is_sync, true) as is_sync
          from graph_reachable_dfs!(
            all_binder_txns_considered,
            (select id as node_id from s)
          ) dfs
          join slice on dfs.node_id = slice.id
          join thread_track on slice.track_id = thread_track.id
          left join android_binder_txns client on dfs.node_id = client.binder_txn_id
          left join android_binder_txns server on dfs.node_id = server.binder_reply_id
          order by ts;
        `);
        await ctx.engine.query(`
          include perfetto module intervals.intersect;

          create or replace perfetto table __enhanced_binder_for_slice_${sliceId} as
          with foo as (
            select
              bfs.id as binder_id,
              bfs.name as binder_name,
              ii.ts,
              ii.dur,
              tstate.utid,
              thread.upid,
              tstate.cpu,
              tstate.state,
              tstate.io_wait,
              (
                select name
                from thread_slice tslice
                where tslice.utid = tstate.utid and tslice.ts < ii.ts
                order by ts desc
                limit 1
              ) as enclosing_slice_name
            from _interval_intersect!(
              (
                select id, ts, dur
                from __binder_for_slice_${sliceId}
                where slice_type IN ('slice', 'server')
                  and is_sync
                  and dur > 0
              ),
              (
                select id, ts, dur
                from thread_state tstate
                where
                  tstate.utid in (
                    select distinct utid
                    from __binder_for_slice_${sliceId}
                    where
                      slice_type IN ('slice', 'server')
                      and is_sync
                      and dur > 0
                  )
                  and dur > 0
              ),
              ()
            ) ii
            join __binder_for_slice_${sliceId} bfs on ii.id_0 = bfs.id
            join thread_state tstate on ii.id_1 = tstate.id
            join thread using (utid)
            where bfs.utid = tstate.utid
          )
          select
            *,
            case
              when state = 'S' and enclosing_slice_name = 'binder transaction' then 'Waiting for server'
              when state = 'S' and enclosing_slice_name GLOB 'Lock*' then 'Waiting for lock'
              when state = 'S' and enclosing_slice_name GLOB 'Monitor*' then 'Waiting for contention'
              when state = 'S' then 'Sleeping'
              when state = 'R' then 'Waiting for CPU'
              when state = 'Running' then 'Running on CPU ' || foo.cpu
              when state GLOB 'R*' then 'Runnable'
              when state GLOB 'D*' and io_wait then 'IO'
              when state GLOB 'D*' and not io_wait then 'Unint-sleep'
            end as name
          from foo
          order by binder_id;
        `);

        const res = await ctx.engine.query(`
          select id, name
          from __binder_for_slice_${sliceId} bfs
          where slice_type IN ('slice', 'server')
            and dur > 0
          order by ts
        `);
        const it = res.iter({
          id: NUM,
          name: STR,
        });
        for (; it.valid(); it.next()) {
          await addDebugSliceTrack(
            ctx,
            {
              sqlSource: `
                SELECT ts, dur, name
                FROM __enhanced_binder_for_slice_${sliceId}
                WHERE binder_id = ${it.id}
              `,
            },
            it.name,
            {ts: 'ts', dur: 'dur', name: 'name'},
            [],
          );
        }
      },
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.AndroidClientServer',
  plugin: AndroidClientServer,
};
