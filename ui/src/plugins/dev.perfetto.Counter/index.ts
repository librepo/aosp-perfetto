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
import {TrackNode, Workspace} from '../../public/workspace';
import {NUM, NUM_NULL, STR, STR_NULL} from '../../trace_processor/query_result';
import ProcessThreadGroupsPlugin from '../dev.perfetto.ProcessThreadGroups';
import StandardGroupsPlugin, {
  StandardGroup,
} from '../dev.perfetto.StandardGroups';

import {CounterSelectionAggregator} from './counter_selection_aggregator';
import {TraceProcessorCounterTrack} from './trace_processor_counter_track';

type CounterMode = CounterOptions['yMode'];

interface GroupSchema {
  name: string;
  expanded?: true;
}

interface ClassificationSchema {
  classification: string;
  group: string | GroupSchema | undefined;
  scope: 'PROCESS' | 'THREAD' | StandardGroup | undefined;
  shareYAxis?: true;
  mode?: CounterMode;
}

const SCHEMAS: ReadonlyArray<ClassificationSchema> = [
  {
    classification: 'acpm_cooling_device_counter',
    group: 'ACPM Cooling Devices',
    scope: 'THERMALS',
  },
  {
    classification: 'acpm_thermal_temperature',
    group: 'ACPM Temperature',
    scope: 'THERMALS',
  },
  {
    classification: 'android_energy_estimation_breakdown_per_uid',
    group: 'Android Energy Estimates (per uid)',
    scope: 'POWER',
  },
  {
    classification: 'android_energy_estimation_breakdown',
    group: 'Android Energy Estimates',
    scope: 'POWER',
  },
  {
    classification: 'atrace_counter',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'battery_counter',
    group: 'Battery Counters',
    scope: 'POWER',
  },
  {
    classification: 'battery_stats',
    group: 'Battery Stats',
    scope: 'POWER',
  },
  {
    classification: 'bcl_irq',
    group: 'BCL IRQ',
    scope: undefined,
  },
  {
    classification: 'block_io',
    group: 'Block IO',
    scope: 'IO',
  },
  {
    classification: 'buddyinfo',
    group: 'Buddyinfo',
    scope: 'MEMORY',
  },
  {
    classification: 'chrome_process_stats',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'clock_frequency',
    group: 'Clock Frequency',
    scope: 'HARDWARE',
  },
  {
    classification: 'clock_state',
    group: 'Clock State',
    scope: 'HARDWARE',
  },
  {
    classification: 'cooling_device_counter',
    group: 'Cooling Devices',
    scope: 'THERMALS',
  },
  {
    classification: 'cpu_capacity',
    group: 'CPU Capacity',
    scope: 'CPU',
  },
  {
    classification: 'cpu_frequency_throttle',
    group: 'CPU Frequency Throttling',
    scope: 'CPU',
  },
  {
    classification: 'cpu_idle_state',
    group: 'CPU Idle State',
    scope: 'CPU',
  },
  {
    classification: 'cpu_max_frequency_limit',
    group: 'CPU Max Frequency',
    scope: 'CPU',
  },
  {
    classification: 'cpu_min_frequency_limit',
    group: 'CPU Min Frequency',
    scope: 'CPU',
  },
  {
    classification: 'cpu_nr_running',
    group: 'CPU Number Running',
    scope: 'CPU',
  },
  {
    classification: 'cpu_utilization',
    group: 'CPU Utilization',
    scope: 'CPU',
  },
  {
    classification: 'cpustat',
    group: 'CPU Stat',
    scope: 'CPU',
  },
  {
    classification: 'cros_ec_sensorhub_data',
    group: 'ChromeOS EC Sensorhub',
    scope: 'HARDWARE',
  },
  {
    classification: 'diskstat',
    group: 'Diskstat',
    scope: 'IO',
  },
  {
    classification: 'entity_state',
    group: 'Entity Residency',
    shareYAxis: true,
    mode: 'rate',
    scope: 'POWER',
  },
  {
    classification: 'f2fs_iostat_latency',
    group: 'F2FS IOStat Latency',
    scope: 'IO',
  },
  {
    classification: 'f2fs_iostat',
    group: 'F2FS IOStat',
    scope: 'IO',
  },
  {
    classification: 'fastrpc_change',
    group: 'Fastrpc',
    scope: 'PROCESS',
  },
  {
    classification: 'fastrpc',
    group: 'Fastrpc',
    scope: 'HARDWARE',
  },
  {
    classification: 'fuchsia_counter',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'global_track_event',
    group: undefined,
    scope: undefined,
  },
  {
    classification: 'gpu_counter',
    group: 'GPU Counters',
    scope: 'GPU',
  },
  // TODO(lalitm): move this to plugin.
  // {
  //   classification: 'gpu_frequency',
  //   group: 'GPU Frequency',
  //   shareYAxis: true,
  //   scope: 'GPU',
  // },
  {
    classification: 'gpu_memory',
    group: undefined,
    scope: 'GPU',
  },
  {
    classification: 'ion_change',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'ion',
    group: undefined,
    scope: 'MEMORY',
  },
  {
    classification: 'json_counter_thread_fallback',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'json_counter',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'linux_device_frequency',
    group: 'Linux Device Frequency',
    scope: 'HARDWARE',
  },
  {
    classification: 'linux_rpm',
    group: 'Linux RPM',
    scope: 'HARDWARE',
  },
  {
    classification: 'meminfo',
    group: 'Meminfo',
    scope: 'MEMORY',
  },
  {
    classification: 'metatrace_counter',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'mm_event_thread_fallback',
    group: 'MM Event',
    scope: 'THREAD',
  },
  {
    classification: 'mm_event',
    group: 'MM Event',
    scope: 'PROCESS',
  },
  {
    classification: 'net_kfree_skb',
    group: 'Network Packet Frees',
    scope: 'NETWORK',
  },
  {
    classification: 'net_receive',
    group: 'Network Receive',
    mode: 'rate',
    scope: 'NETWORK',
  },
  {
    classification: 'net_transmit',
    group: 'Network Send',
    mode: 'rate',
    scope: 'NETWORK',
  },
  {
    classification: 'num_forks',
    group: undefined,
    scope: 'SYSTEM',
  },
  {
    classification: 'num_irq_total',
    group: undefined,
    scope: 'SYSTEM',
  },
  {
    classification: 'num_irq',
    group: 'IRQ Count',
    scope: 'SYSTEM',
  },
  {
    classification: 'num_softirq_total',
    group: undefined,
    scope: 'SYSTEM',
  },
  {
    classification: 'num_softirq',
    group: 'Softirq Count',
    scope: 'SYSTEM',
  },
  {
    classification: 'oom_score_adj_thread_fallback',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'oom_score_adj',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'perf_counter',
    group: 'perf counters',
    scope: 'HARDWARE',
  },
  {
    classification: 'pixel_cpm_counters',
    group: 'CPM Counters',
    scope: 'THERMALS',
  },
  {
    classification: 'power_rails',
    group: 'Power Rails',
    shareYAxis: true,
    mode: 'rate',
    scope: 'POWER',
  },
  {
    classification: 'proc_stat_runtime',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'process_counter_track_event',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'process_gpu_memory',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'process_memory_thread_fallback',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'process_memory',
    group: undefined,
    scope: 'PROCESS',
  },
  {
    classification: 'psi',
    group: 'PSI',
    mode: 'rate',
    scope: 'SYSTEM',
  },
  {
    classification: 'screen_state',
    group: 'Screen State',
    scope: 'SYSTEM',
  },
  {
    classification: 'smaps',
    group: 'smaps',
    scope: 'MEMORY',
  },
  {
    classification: 'sysprop_counter',
    group: undefined,
    scope: 'SYSTEM',
  },
  {
    classification: 'thermal_temperature_sys',
    group: 'Temperature (/sys)',
    scope: 'THERMALS',
  },
  {
    classification: 'thermal_temperature',
    group: 'Temperature',
    scope: 'THERMALS',
  },
  {
    classification: 'thread_counter_track_event',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'thread_instructions',
    group: undefined,
    scope: 'THREAD',
  },
  {
    classification: 'ufs_clkgating',
    group: undefined,
    scope: 'IO',
  },
  {
    classification: 'ufs_command_count',
    group: undefined,
    scope: 'IO',
  },
  {
    classification: 'virtgpu_latency',
    group: 'Virtgpu Latency',
    scope: 'GPU',
  },
  {
    classification: 'virtgpu_num_free',
    group: 'Virtgpu num_free',
    scope: 'GPU',
  },
  {
    classification: 'vmstat',
    group: 'vmstat',
    scope: 'MEMORY',
  },
  {
    classification: 'vulkan_device_mem_allocation',
    group: 'Vulkan Allocations',
    scope: 'GPU',
  },
  {
    classification: 'vulkan_device_mem_bind',
    group: 'Vulkan Binds',
    scope: 'GPU',
  },
  {
    classification: 'vulkan_driver_mem',
    group: 'Vulkan Driver Memory',
    scope: 'GPU',
  },
];

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.Counter';
  static readonly dependencies = [
    ProcessThreadGroupsPlugin,
    StandardGroupsPlugin,
  ];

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
      order by ct.name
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
      switch (schema.scope) {
        case 'PROCESS': {
          const process = assertExists(
            ctx.plugins
              .getPlugin(ProcessThreadGroupsPlugin)
              .getGroupForProcess(assertExists(upid)),
          );
          getGroupByName(process, schema.group, upid).addChildInOrder(track);
          break;
        }
        case 'THREAD': {
          const thread = assertExists(
            ctx.plugins
              .getPlugin(ProcessThreadGroupsPlugin)
              .getGroupForThread(assertExists(utid)),
          );
          getGroupByName(thread, schema.group, utid).addChildInOrder(track);
          break;
        }
        case undefined:
          getGroupByName(ctx.workspace, schema.group, upid).addChildInOrder(
            track,
          );
          break;
        default:
          const group = ctx.plugins
            .getPlugin(StandardGroupsPlugin)
            .getOrCreatStandardGroup(ctx.workspace, schema.scope);
          getGroupByName(group, schema.group, upid).addChildInOrder(track);
          break;
      }
    }

    ctx.selection.registerAreaSelectionAggregator(
      new CounterSelectionAggregator(),
    );
  }
}

function getGroupByName(
  node: TrackNode | Workspace,
  group: string | GroupSchema | undefined,
  scopeId: number | null,
) {
  if (group === undefined) {
    return node;
  }
  const name = typeof group === 'string' ? group : group.name;
  const expanded = typeof group === 'string' ? false : group.expanded ?? false;
  const groupId = `counter_group_${scopeId}_${name.toLowerCase().replace(' ', '_')}`;
  const groupNode = node.getTrackById(groupId);
  if (groupNode) {
    return groupNode;
  }
  const newGroup = new TrackNode({
    uri: `/${group}`,
    id: groupId,
    isSummary: true,
    title: name,
    collapsed: !expanded,
  });
  node.addChildInOrder(newGroup);
  return newGroup;
}
