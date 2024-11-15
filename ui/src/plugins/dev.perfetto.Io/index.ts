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
import {createQueryCounterTrack} from '../../public/lib/tracks/query_counter_track';
import {Engine} from '../../trace_processor/engine';
import {NUM} from '../../trace_processor/query_result';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.Io';
  async onTraceLoad(ctx: Trace) {
    await ctx.engine.query(`INCLUDE PERFETTO MODULE linux.block_io`);
    const devices = await this.lookupDevices(ctx.engine);
    const group = new TrackNode({
      title: 'Queued IO requests',
      sortOrder: -5,
      isSummary: true,
    });
    for (const device of devices) {
      const uri = `/queued_io_request_count/device_${device}`;
      const title = deviceToString(device);
      const track = await createQueryCounterTrack({
        trace: ctx,
        uri,
        data: {
          sqlSource:
            `SELECT ts, ops_in_queue_or_device as value
            FROM linux_active_block_io_operations_by_device
            WHERE dev = ${String(device)}`
        },
      });
      ctx.tracks.registerTrack({
        uri,
        title,
        tags: {
          device: device,
          groupName: 'Queued IO requests',
        },
        track,
      });
      const node = new TrackNode({uri, title});
      group.addChildInOrder(node);
    }
    if (group.children.length) {
      ctx.workspace.addChildInOrder(group);
    }
  }

  private async lookupDevices(engine: Engine): Promise<number[]> {
    const query =
      'SELECT DISTINCT dev FROM linux_active_block_io_operations_by_device ORDER BY dev';
    const result = await engine.query(query);
    const it = result.iter({dev: NUM});

    const devs: number[] = [];

    for (; it.valid(); it.next()) {
      devs.push(it.dev);
    }

    return devs;
  }
}

function getMajorMinorFromDevice(dev: number): [number, number] {
  // dev assumes to be a userland dev_t value.
  // dev = ((minor upper 12bits) << 20) | (major << 8) | (minor lower 8bits)
  const major = (dev >>> 8) & ((1 << 12) - 1);
  const minor = (dev & ((1 << 8) - 1)) | ((dev >>> 20) << 8);
  return [major, minor]
}

function deviceToString(dev: number): string {
  const [major, minor] = getMajorMinorFromDevice(dev);
  return `dev major:${major} minor:${minor}`;
}
