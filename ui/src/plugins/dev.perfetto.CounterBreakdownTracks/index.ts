// Copyright (C) 2025 The Android Open Source Project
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

import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import ExplorePagePlugin from '../dev.perfetto.ExplorePage';
import {
  BreakdownTrackAggType,
  BreakdownTracks,
} from './counter_breakdown_tracks';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.BreakdownTracks';
  static readonly dependencies = [ExplorePagePlugin];

  async onTraceLoad(ctx: Trace): Promise<void> {
    const binderCounterBreakdowns = new BreakdownTracks({
      trace: ctx,
      modules: [
        'android.binder',
        'android.binder_breakdown',
        'intervals.overlap',
      ],
      aggregationType: BreakdownTrackAggType.COUNT,
      aggregation: {
        columns: [
          'server_process',
          'interface',
          'aidl_name',
          'client_process',
          'client_thread',
        ],
        tsCol: 'client_ts',
        durCol: 'client_dur',
        tableName: 'android_binder_txns',
      },
      slice: {
        columns: ['client_process'],
        tableName: 'android_binder_txns',
        tsCol: 'client_ts',
        durCol: 'client_dur',
      },
      pivots: {
        columns: [`(aidl_name || ' blocked on ' || reason)`],
        tableName: 'android_binder_client_server_breakdown',
        tsCol: 'ts',
        durCol: 'dur',
        joins: [
          {
            joinTableName: 'android_binder_client_server_breakdown',
            joinColumns: ['binder_txn_id'],
          },
        ],
      },
    });

    ctx.workspace.addChildInOrder(await binderCounterBreakdowns.createTracks());

    const gcBreakdownTracks = new BreakdownTracks({
      trace: ctx,
      modules: ['android.garbage_collection'],
      aggregationType: BreakdownTrackAggType.COUNT,
      aggregation: {
        tableName: 'android_garbage_collection_events',
        columns: ['process_name', 'thread_name'],
        tsCol: 'gc_ts',
        durCol: 'gc_dur',
      },
    });

    ctx.workspace.addChildInOrder(await gcBreakdownTracks.createTracks());

    ctx.engine.query(`
        CREATE OR REPLACE PERFETTO TABLE proc_mem
        AS
        WITH
          x AS (
            SELECT
              c.ts,
              IFNULL(lead(c.ts) OVER (PARTITION BY track_id ORDER BY c.ts), trace_bounds.end_ts) - ts
                AS dur,
              process.upid,
              process.name AS process_name,
              IIF(t.name = 'Heap size (KB)', 'mem.heap', t.name) AS track_name,
              CAST(c.value AS INT) AS value
            FROM counter c, trace_bounds
            JOIN process_counter_track t
              ON c.track_id = t.id
            INNER JOIN process
              USING (upid)
            WHERE
              t.name = 'mem.rss.anon'
              OR t.name = 'mem.swap'
              OR t.name = 'mem.rss.file'
              OR t.name = 'mem.rss.shmem'
              OR t.name = 'mem.unreclaimable'
              OR t.name = 'mem.rss'
          )
        SELECT ts, dur, upid, process_name, track_name, value FROM x;
      `);

    const rssBreakdownTracks = new BreakdownTracks({
      trace: ctx,
      aggregationType: BreakdownTrackAggType.MAX,
      aggregation: {
        columns: ['process_name', 'track_name'],
        tableName: 'proc_mem',
        valueCol: 'value',
        tsCol: 'ts',
        durCol: 'dur',
      },
    });

    ctx.workspace.addChildInOrder(await rssBreakdownTracks.createTracks());
  }
}
