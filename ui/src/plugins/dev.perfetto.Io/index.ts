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
        DROP VIEW IF EXISTS block_io_start_slices;
        CREATE VIEW block_io_start_slices AS
        SELECT
          -- timestamp when this event happened
          ts,
          -- name of the event (block_io_start)
          name,
          -- device identifier (dev_t)
          args.int_value as dev,
          -- happening order of this event in the same event type for the device
          ROW_NUMBER() OVER (PARTITION BY args.int_value ORDER BY ts) as count
        FROM ftrace_event
        JOIN args ON ftrace_event.arg_set_id = args.arg_set_id AND args.key = 'dev'
        WHERE name = 'block_io_start';
        
        -- Table for block_io_done event
        DROP VIEW IF EXISTS block_io_done_slices;
        CREATE VIEW block_io_done_slices AS
        SELECT
          -- timestamp when this event happened
          ts,
          -- name of the event (block_io_done)
          name,
          -- device identifier (dev_t)
          args.int_value as dev,
          -- happening order of this event in the same event type for the device
          ROW_NUMBER() OVER (PARTITION BY args.int_value ORDER BY ts) as count
        FROM ftrace_event
        JOIN args ON ftrace_event.arg_set_id = args.arg_set_id AND args.key = 'dev'
        WHERE name = 'block_io_done';
        
        -- Table tracking the number of remaining IO requests
        DROP TABLE IF EXISTS block_io_requests_in_queue_or_device;
        CREATE PERFETTO TABLE block_io_requests_in_queue_or_device (
            -- timestamp when block_io_start or block_io_done happened
            ts INT,
            -- the device processing the IO request
            dev INT,
            -- the number of events in the kernel IO queue or the device
            req_in_queue_or_device INT
        ) AS
        WITH block_io_start_done_slices AS (
            SELECT * FROM block_io_start_slices
            UNION SELECT * FROM block_io_done_slices
            ORDER BY ts
        )
        SELECT
          ts,
          dev,
          CASE name
            WHEN 'block_io_start' THEN
              -- current order of block_io_start - last order of block_io_end
              count - IFNULL(MAX(count) FILTER(WHERE name = 'block_io_done') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0)
            ELSE
              -- last order of block_io_start - current order of block_io_end
              IFNULL(MAX(count) FILTER(WHERE name = 'block_io_start') OVER (PARTITION BY dev ORDER BY ts ASC ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0) - count
          END as req_in_queue_or_device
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
    const query =
      'SELECT DISTINCT dev FROM block_io_requests_in_queue_or_device ORDER BY dev';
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
  // Somehow dev value is encoded as (major << 8) | minor instead of 20 bits shift used in dev_t.
  const major = dev >>> 8;
  const minor = dev & ((1 << 8) - 1);
  return `dev (${dev}) major:${major} minor:${minor}`;
}
