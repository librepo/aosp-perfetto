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
  Plugin,
  PluginContextTrace,
  PluginDescriptor,
  STR,
} from '../../public';
import {ASYNC_SLICE_TRACK_KIND} from '../../tracks/async_slices';
import {AsyncSliceTrackV2} from '../../tracks/async_slices/async_slice_track_v2';

function splitCsvString(csvString: string): number[] {
  // Handle empty or undefined input
  if (!csvString) {
    return []; // Return an empty array if the input is empty
  }

  const numberStrings = csvString.split(',');

  // Convert each string to a number and handle potential errors
  const numbers: number[] = numberStrings.map(str => {
    const num = parseFloat(str.trim()); // Trim whitespace before parsing
    if (isNaN(num)) {
      throw new Error(`Invalid number format in CSV string: ${str}`);
    }
    return num;
  });

  return numbers;
}

// This plugin renders visualizations of runtime power state transitions for
// Linux kernel devices (devices managed by Linux drivers).
class LinuxKernelDevices implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const result = await ctx.engine.query(`
      select
        t.name,
        group_concat(t.id) as trackIds
      from track as t
      join linux_device_track as l on
      t.name = l.name
      group by t.name
      order by t.name;
    `);

    const it = result.iter({
      name: STR,
      trackIds: STR,
    });

    for (; it.valid(); it.next()) {
      const trackIds = it.trackIds;
      const displayName = it.name;

      ctx.registerStaticTrack({
        uri: `org.kernel.LinuxKernelDevices#${displayName}`,
        displayName,
        trackIds: splitCsvString(trackIds),
        kind: ASYNC_SLICE_TRACK_KIND,
        trackFactory: ({trackKey}) => {
          return new AsyncSliceTrackV2(
            {
              engine: ctx.engine,
              trackKey,
            },
            1,
            splitCsvString(trackIds),
          );
        },
        groupName: `Linux Kernel Devices`,
      });
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'org.kernel.LinuxKernelDevices',
  plugin: LinuxKernelDevices,
};
