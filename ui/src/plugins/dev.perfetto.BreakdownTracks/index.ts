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

/**
 * The BreakdownTracks plugin can be used as a dependency plugin to create
 * a set of breakdown tracks.
 *
 * For example, the AndroidBinderViz plugin
 * uses uses this to create a set of breakdown tracks for binder
 * transaction counts.
 */
export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.BreakdownTracks';

  /**
   * Usage: You can create your own breakdown tracks
   * in a separate plugin as shown in the following example.
   *
   * Example 1: Garbage Collection
   *
   * const gcBreakdownTracks = new BreakdownTracks({
   *  trace: ctx,
   *   trackTitle: 'Garbage Collection Counts',
   *   modules: ['android.garbage_collection'],
   *   aggregationType: BreakdownTrackAggType.COUNT,
   *   aggregation: {
   *     tableName: 'android_garbage_collection_events',
   *     columns: ['process_name', 'thread_name'],
   *     tsCol: 'gc_ts',
   *     durCol: 'gc_dur',
   *   },
   * });
   *
   * // This will add the breakdown tracks to the timeline view by default
   * ctx.workspace.addChildInOrder(await gcBreakdownTracks.createTracks());
   *
   * Example 2. With custom table and MAX aggregation.
   *
   * You can create your own table and pass this table into the breakdown.
   *
   *    ctx.engine.query(`
   *     CREATE OR REPLACE PERFETTO TABLE _breakdown_tracks_proc_mem
   *     AS
   *     WITH
   *       x AS (
   *         SELECT
   *           c.ts,
   *           IFNULL(lead(c.ts) OVER (PARTITION BY track_id ORDER BY c.ts), trace_bounds.end_ts) - ts
   *             AS dur,
   *           process.upid,
   *           process.name AS process_name,
   *           IIF(t.name = 'Heap size (KB)', 'mem.heap', t.name) AS track_name,
   *           CAST(c.value AS INT) AS value
   *         FROM counter c, trace_bounds
   *         JOIN process_counter_track t
   *           ON c.track_id = t.id
   *         INNER JOIN process
   *           USING (upid)
   *         WHERE
   *           t.name = 'mem.rss.anon'
   *           OR t.name = 'mem.swap'
   *           OR t.name = 'mem.rss.file'
   *           OR t.name = 'mem.rss.shmem'
   *           OR t.name = 'mem.unreclaimable'
   *           OR t.name = 'mem.rss'
   *       )
   *     SELECT ts, dur, upid, process_name, track_name, value FROM x;
   *   `);
   *
   *   const rssBreakdownTracks = new BreakdownTracks({
   *     trace: ctx,
   *     trackTitle: 'Max RSS Usage',
   *     aggregationType: BreakdownTrackAggType.MAX,
   *     aggregation: {
   *       columns: ['process_name', 'track_name'],
   *       tableName: '_breakdown_tracks_proc_mem',
   *       valueCol: 'value',
   *       tsCol: 'ts',
   *       durCol: 'dur',
   *     },
   *   });
   *
   * ctx.workspace.addChildInOrder(await rssBreakdownTracks.createTracks());
   *
   *
   */
}
