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

import {TrackNode} from '../../public/workspace';
import {Trace} from '../../public/trace';
import {PerfettoPlugin} from '../../public/plugin';
import {QueuedIoRequestCounterTrack} from './queued_io_request_counter_track';
import {Engine} from '../../trace_processor/engine';
import {NUM} from '../../trace_processor/query_result';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.Io';
  async onTraceLoad(ctx: Trace) {
    await ctx.engine.query(`
        -- Table for block_io_start event
        DROP TABLE IF EXISTS block_io_start_slices;
        CREATE PERFETTO TABLE block_io_start_slices AS
        SELECT
          ts, name, cpu, utid, ucpu,
          args1.int_value as dev,
          args2.int_value as sector,
          args3.int_value as nr_sector,
          args4.int_value as bytes,
          args5.int_value as ioprio,
          args6.string_value as comm,
          ROW_NUMBER() OVER (PARTITION BY args1.int_value ORDER BY ts) as count
        FROM ftrace_event
        JOIN args args1 ON ftrace_event.arg_set_id = args1.arg_set_id AND args1.key = 'dev'
        JOIN args args2 ON ftrace_event.arg_set_id = args2.arg_set_id AND args2.key = 'sector'
        JOIN args args3 ON ftrace_event.arg_set_id = args3.arg_set_id AND args3.key = 'nr_sector'
        JOIN args args4 ON ftrace_event.arg_set_id = args4.arg_set_id AND args4.key = 'bytes'
        JOIN args args5 ON ftrace_event.arg_set_id = args5.arg_set_id AND args5.key = 'ioprio'
        JOIN args args6 ON ftrace_event.arg_set_id = args6.arg_set_id AND args6.key = 'comm'
        WHERE name = 'block_io_start';
        
        -- Table for block_io_done event
        DROP VIEW IF EXISTS block_io_done_slices;
        CREATE VIEW block_io_done_slices AS
        SELECT
          ts, name, cpu, utid, ucpu,
          args1.int_value as dev,
          args2.int_value as sector,
          args3.int_value as nr_sector,
          args4.int_value as bytes,
          args5.int_value as ioprio,
          args6.string_value as comm,
          ROW_NUMBER() OVER (PARTITION BY args1.int_value ORDER BY ts) as count
        FROM ftrace_event
        JOIN args args1 ON ftrace_event.arg_set_id = args1.arg_set_id AND args1.key = 'dev'
        JOIN args args2 ON ftrace_event.arg_set_id = args2.arg_set_id AND args2.key = 'sector'
        JOIN args args3 ON ftrace_event.arg_set_id = args3.arg_set_id AND args3.key = 'nr_sector'
        JOIN args args4 ON ftrace_event.arg_set_id = args4.arg_set_id AND args4.key = 'bytes'
        JOIN args args5 ON ftrace_event.arg_set_id = args5.arg_set_id AND args5.key = 'ioprio'
        JOIN args args6 ON ftrace_event.arg_set_id = args6.arg_set_id AND args6.key = 'comm'
        WHERE name = 'block_io_done';
        
        -- Table for block_rq_issue event (currently unused)
        DROP TABLE IF EXISTS block_rq_issue_slices;
        CREATE PERFETTO TABLE block_rq_issue_slices AS
        SELECT
          ts, name, cpu, utid, ucpu,
          args1.int_value as dev,
          args2.int_value as sector,
          args3.int_value as nr_sector,
          args4.int_value as bytes,
          args5.int_value as ioprio,
          args6.string_value as comm
          --ROW_NUMBER() OVER (PARTITION BY dev ORDER BY ts) as count
        FROM ftrace_event
        JOIN args args1 ON ftrace_event.arg_set_id = args1.arg_set_id AND args1.key = 'dev'
        JOIN args args2 ON ftrace_event.arg_set_id = args2.arg_set_id AND args2.key = 'sector'
        JOIN args args3 ON ftrace_event.arg_set_id = args3.arg_set_id AND args3.key = 'nr_sector'
        JOIN args args4 ON ftrace_event.arg_set_id = args4.arg_set_id AND args4.key = 'bytes'
        JOIN args args5 ON ftrace_event.arg_set_id = args5.arg_set_id AND args5.key = 'ioprio'
        JOIN args args6 ON ftrace_event.arg_set_id = args6.arg_set_id AND args6.key = 'comm'
        WHERE name = 'block_rq_issue';
        
        -- Concatenate block_io_start_done_slices and block_io_start_done_slices
        DROP TABLE IF EXISTS block_io_start_done_slices;
        CREATE PERFETTO TABLE block_io_start_done_slices AS
        SELECT *
        FROM block_io_start_slices
        UNION SELECT * FROM block_io_done_slices
        ORDER BY ts;
        
        DROP TABLE IF EXISTS block_io_start_done_slices2;
        CREATE PERFETTO TABLE block_io_start_done_slices2 AS
        SELECT *,
          -- the number of requests in kernel's IO request queue or the device
          CASE name
            WHEN 'block_io_start' THEN
              count - IFNULL(MAX(count) FILTER(WHERE name = 'block_io_done') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0)
            ELSE
              IFNULL(MAX(count) FILTER(WHERE name = 'block_io_start') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0) - count
          END as req_in_queue
        FROM block_io_start_done_slices;
    `);
    const devices = await this.lookupDevices(ctx.engine);
    const group = new TrackNode({
      title: 'Queued IO requests',
      sortOrder: -5,
      isSummary: true,
    });
    for (const device of devices) {
      const uri = `/queued_io_request_count/device_${device}`;
      const title = deviceToString(device);
      ctx.tracks.registerTrack({
        uri,
        title,
        tags: {
          device: device,
          groupName: 'Queued IO requests',
        },
        track: new QueuedIoRequestCounterTrack({trackUri: uri}, ctx, device),
      });
      const track = new TrackNode({uri, title});
      group.addChildInOrder(track);
    }
    if (group.children.length) {
      ctx.workspace.addChildInOrder(group);
    }
  }

  private async lookupDevices(engine: Engine): Promise<number[]> {
    const query = 'SELECT DISTINCT dev FROM block_io_start_slices ORDER BY dev';
    const result = await engine.query(query);
    const it = result.iter({dev: NUM});

    const devs: number[] = [];

    for (; it.valid(); it.next()) {
      devs.push(it.dev);
    }

    return devs;
  }
}

function deviceToString(dev: number): string {
  // Assumes `dev` is a dev_t value.
  const major = dev >>> 20;
  const minor = dev & ((1 << 20) - 1);
  return `dev (${dev}) major:${major} minor:${minor}`;
}
