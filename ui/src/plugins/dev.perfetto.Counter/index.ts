// Copyright (C) 2021 The Android Open Source Project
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
import {CounterOptions} from '../../components/tracks/base_counter_track';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {COUNTER_TRACK_KIND} from '../../public/track_kinds';
import {TrackNode} from '../../public/workspace';
import {NUM, NUM_NULL, STR, STR_NULL} from '../../trace_processor/query_result';
import ProcessThreadGroupsPlugin from '../dev.perfetto.ProcessThreadGroups';

import {CounterSelectionAggregator} from './counter_selection_aggregator';
import {TraceProcessorCounterTrack} from './trace_processor_counter_track';

type CounterMode = CounterOptions['yMode'];

interface ClassificationSchema {
  classification: string;
  groupName: string | undefined;
  wellKnownScope?: 'PROCESS' | 'THREAD';
  shareYAxis?: true;
  mode?: CounterMode;
}

const SCHEMAS: ReadonlyArray<ClassificationSchema> = [
  {
    classification: 'acpm_cooling_device_counter',
    groupName: 'ACPM Cooling Devices',
  },
  {
    classification: 'acpm_thermal_temperature',
    groupName: 'ACPM Temperature',
  },
  {
    classification: 'android_energy_estimation_breakdown_per_uid',
    groupName: 'Android Energy Estimates (per uid)',
  },
  {
    classification: 'android_energy_estimation_breakdown',
    groupName: 'Android Energy Estimates',
  },
  {
    classification: 'atrace_counter',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'battery_counter',
    groupName: 'Battery Counters',
  },
  {
    classification: 'battery_stats',
    groupName: 'Battery Stats',
  },
  {
    classification: 'bcl_irq',
    groupName: 'BCL IRQ',
  },
  {
    classification: 'block_io',
    groupName: 'Block IO',
  },
  {
    classification: 'buddyinfo',
    groupName: 'Buddyinfo',
  },
  {
    classification: 'chrome_process_stats',
    groupName: undefined,
  },
  {
    classification: 'clock_frequency',
    groupName: 'Clock Frequency',
  },
  {
    classification: 'clock_state',
    groupName: 'Clock State',
  },
  {
    classification: 'cooling_device_counter',
    groupName: 'Cooling Devices',
  },
  {
    classification: 'cpu_capacity',
    groupName: 'CPU Capacity',
  },
  {
    classification: 'cpu_frequency_throttle',
    groupName: 'CPU Frequency Throttling',
  },
  {
    classification: 'cpu_idle_state',
    groupName: 'CPU Idle State',
  },
  {
    classification: 'cpu_max_frequency_limit',
    groupName: 'CPU Max Frequency',
  },
  {
    classification: 'cpu_min_frequency_limit',
    groupName: 'CPU Min Frequency',
  },
  {
    classification: 'cpu_nr_running',
    groupName: 'CPU Number Running',
  },
  {
    classification: 'cpu_utilization',
    groupName: 'CPU Utilizaiton',
  },
  {
    classification: 'cpustat',
    groupName: 'CPU Stat',
  },
  {
    classification: 'cros_ec_sensorhub_data',
    groupName: 'ChromeOS EC Sensorhub',
  },
  {
    classification: 'diskstat',
    groupName: 'Diskstat',
  },
  {
    classification: 'dma_heap_change',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'dma_heap',
    groupName: undefined,
  },
  {
    classification: 'entity_state',
    groupName: 'Entity Residency',
    shareYAxis: true,
    mode: 'rate',
  },
  {
    classification: 'f2fs_iostat_latency',
    groupName: 'F2FS IOStat Latency',
  },
  {
    classification: 'f2fs_iostat',
    groupName: 'F2FS IOStat',
  },
  {
    classification: 'fastrpc_change',
    groupName: 'Fastrpc',
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'fastrpc',
    groupName: 'Fastrpc',
  },
  {
    classification: 'fuchsia_counter',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'global_track_event',
    groupName: undefined,
  },
  {
    classification: 'gpu_counter',
    groupName: 'GPU Counters',
  },
  {
    classification: 'gpu_frequency',
    groupName: 'GPU Frequency',
    shareYAxis: true,
  },
  {
    classification: 'gpu_memory',
    groupName: 'GPU Memory',
  },
  {
    classification: 'ion_change',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'ion',
    groupName: 'ION',
  },
  {
    classification: 'json_counter_thread_fallback',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'json_counter',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'linux_device_frequency',
    groupName: 'Linux Device Frequency',
  },
  {
    classification: 'linux_rpm',
    groupName: 'Linux RPM',
  },
  {
    classification: 'meminfo',
    groupName: 'Meminfo',
  },
  {
    classification: 'metatrace_counter',
    groupName: 'Trace Processor Metatrace',
  },
  {
    classification: 'mm_event_thread_fallback',
    groupName: 'MM Event',
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'mm_event',
    groupName: 'MM Event',
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'net_kfree_skb',
    groupName: 'Network Packet Frees',
  },
  {
    classification: 'net_receive',
    groupName: 'Network Receive',
    mode: 'rate',
  },
  {
    classification: 'net_transmit',
    groupName: 'Network Send',
    mode: 'rate',
  },
  {
    classification: 'num_forks',
    groupName: undefined,
  },
  {
    classification: 'num_irq_total',
    groupName: undefined,
  },
  {
    classification: 'num_irq',
    groupName: 'IRQ Count',
  },
  {
    classification: 'num_softirq_total',
    groupName: undefined,
  },
  {
    classification: 'num_softirq',
    groupName: 'Softirq Count',
  },
  {
    classification: 'oom_score_adj_thread_fallback',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'oom_score_adj',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'perf_counter',
    groupName: 'perf counters',
  },
  {
    classification: 'pixel_cpm_counters',
    groupName: 'CPM Counters',
  },
  {
    classification: 'power_rails',
    groupName: 'Power Rails',
    shareYAxis: true,
    mode: 'rate',
  },
  {
    classification: 'proc_stat_runtime',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'process_counter_track_event',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'process_gpu_memory',
    groupName: undefined,
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'process_memory_thread_fallback',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'process_memory',
    groupName: 'Memory',
    wellKnownScope: 'PROCESS',
  },
  {
    classification: 'psi',
    groupName: 'PSI',
    mode: 'rate',
  },
  {
    classification: 'screen_state',
    groupName: 'Screen State',
  },
  {
    classification: 'smaps',
    groupName: 'smaps',
  },
  {
    classification: 'sysprop_counter',
    groupName: undefined,
  },
  {
    classification: 'thermal_temperature_sys',
    groupName: 'Temperature (/sys)',
  },
  {classification: 'thermal_temperature', groupName: 'Temperature'},
  {
    classification: 'thread_counter_track_event',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'thread_instructions',
    groupName: undefined,
    wellKnownScope: 'THREAD',
  },
  {
    classification: 'ufs_clkgating',
    groupName: undefined,
  },
  {
    classification: 'ufs_command_count',
    groupName: undefined,
  },
  {
    classification: 'virtgpu_latency',
    groupName: 'Virtgpu Latency',
  },
  {
    classification: 'virtgpu_num_free',
    groupName: 'Virtgpu num_free',
  },
  {
    classification: 'vmstat',
    groupName: 'vmstat',
  },
  {
    classification: 'vulkan_device_mem_allocation',
    groupName: 'Vulkan Allocations',
  },
  {
    classification: 'vulkan_device_mem_bind',
    groupName: 'Vulkan Binds',
  },
  {
    classification: 'vulkan_driver_mem',
    groupName: 'Vulkan Driver Memory',
  },
];

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.Counter';
  static readonly dependencies = [ProcessThreadGroupsPlugin];

  async onTraceLoad(ctx: Trace): Promise<void> {
    const result = await ctx.engine.query(`
      select
        ct.classification,
        ct.name,
        ct.id,
        ct.unit,
        extract_arg(ct.dimension_arg_set_id, 'utid') as utid,
        extract_arg(ct.dimension_arg_set_id, 'upid') as upid
      from counter_track ct
      join _counter_track_summary using (id)
    `);

    const schemas = new Map(SCHEMAS.map((x) => [x.classification, x]));
    const it = result.iter({
      classification: STR,
      name: STR,
      id: NUM,
      unit: STR_NULL,
      utid: NUM_NULL,
      upid: NUM_NULL,
    });
    for (; it.valid(); it.next()) {
      const {classification, id: trackId, name: title, utid, upid, unit} = it;
      const schema = schemas.get(classification);
      if (schema === undefined) {
        continue;
      }
      const uri = `/counter_${trackId}`;
      ctx.tracks.registerTrack({
        uri,
        title,
        tags: {
          kind: COUNTER_TRACK_KIND,
          trackIds: [trackId],
        },
        track: new TraceProcessorCounterTrack(
          ctx,
          uri,
          {
            yMode: schema.mode,
            yRangeSharingKey: schema.shareYAxis ? it.classification : undefined,
            unit: unit ?? undefined,
          },
          trackId,
          title,
        ),
      });
      const track = new TrackNode({uri, title});
      switch (schema.wellKnownScope) {
        case 'PROCESS': {
          const group = ctx.plugins
            .getPlugin(ProcessThreadGroupsPlugin)
            .getGroupForProcess(assertExists(upid));
          group?.addChildInOrder(track);
          break;
        }
        case 'PROCESS': {
          const group = ctx.plugins
            .getPlugin(ProcessThreadGroupsPlugin)
            .getGroupForThread(assertExists(utid));
          group?.addChildInOrder(track);
          break;
        }
        default:
          ctx.workspace.addChildInOrder(track);
          break;
      }
    }

    ctx.selection.registerAreaSelectionAggregator(
      new CounterSelectionAggregator(),
    );
  }
}
