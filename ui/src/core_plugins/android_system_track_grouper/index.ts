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

import {Optional} from '../../base/utils';
import {
  PerfettoPlugin,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import {getMiscGlobalTracksGroup} from '../../public/standard_groups';
import {GroupNode, TrackNode, Workspace} from '../../public/workspace';

/**
 * This plugin is responsible for grouping all the Linux/Android OS-specific
 * tracks that come from generic counter and slice tracks (i.e. that are NOT
 * added by specific plugins like perfetto.AndroidLog). The rationale is that if
 * a track is created by a specific plugin, that plugin should have a good
 * idea on which group is right for the track, the grouping decision should not
 * be delegated to somewhere else.
 * This class really is a mechanism to pull some generic atrace and kernel
 * counter tracks and give them a proper taxonomy.
 */

const MEM_DMA_COUNTER_NAME = 'mem.dma_heap';
const MEM_DMA = 'mem.dma_buffer';
const MEM_ION = 'mem.ion';
const F2FS_IOSTAT_TAG = 'f2fs_iostat.';
const F2FS_IOSTAT_GROUP_NAME = 'f2fs_iostat';
const F2FS_IOSTAT_LAT_TAG = 'f2fs_iostat_latency.';
const F2FS_IOSTAT_LAT_GROUP_NAME = 'f2fs_iostat_latency';
const DISK_IOSTAT_TAG = 'diskstat.';
const DISK_IOSTAT_GROUP_NAME = 'diskstat';
const BUDDY_INFO_TAG = 'mem.buddyinfo';
const UFS_CMD_TAG_REGEX = new RegExp('^io.ufs.command.tag.*$');
const UFS_CMD_TAG_GROUP = 'io.ufs.command.tags';
// NB: Userspace wakelocks start with "WakeLock" not "Wakelock".
const KERNEL_WAKELOCK_REGEX = new RegExp('^Wakelock.*$');
const KERNEL_WAKELOCK_GROUP = 'Kernel wakelocks';
const NETWORK_TRACK_REGEX = new RegExp('^.* (Received|Transmitted)( KB)?$');
const NETWORK_TRACK_GROUP = 'Networking';
const ENTITY_RESIDENCY_REGEX = new RegExp('^Entity residency:');
const ENTITY_RESIDENCY_GROUP = 'Entity residency';
const UCLAMP_REGEX = new RegExp('^UCLAMP_');
const UCLAMP_GROUP = 'Scheduler Utilization Clamping';
const POWER_RAILS_GROUP = 'Power Rails';
const POWER_RAILS_REGEX = new RegExp('^power.');
const FREQUENCY_GROUP = 'Frequency Scaling';
const TEMPERATURE_REGEX = new RegExp('^.* Temperature$');
const TEMPERATURE_GROUP = 'Temperature';
const IRQ_GROUP = 'IRQs';
const IRQ_REGEX = new RegExp('^(Irq|SoftIrq) Cpu.*');
const CHROME_TRACK_REGEX = new RegExp('^Chrome.*|^InputLatency::.*');
const CHROME_TRACK_GROUP = 'Chrome Global Tracks';

function groupGlobalIonTracks(workspace: Workspace): void {
  const ionTracks: TrackNode[] = [];
  let hasSummary = false;

  for (const track of workspace.children) {
    if (!(track instanceof TrackNode)) continue;

    const isIon = track.displayName.startsWith(MEM_ION);
    const isIonCounter = track.displayName === MEM_ION;
    const isDmaHeapCounter = track.displayName === MEM_DMA_COUNTER_NAME;
    const isDmaBuffferSlices = track.displayName === MEM_DMA;
    if (isIon || isIonCounter || isDmaHeapCounter || isDmaBuffferSlices) {
      ionTracks.push(track);
    }
    hasSummary = hasSummary || isIonCounter;
    hasSummary = hasSummary || isDmaHeapCounter;
  }

  if (ionTracks.length === 0 || !hasSummary) {
    return;
  }

  let group: Optional<GroupNode>;
  for (const track of ionTracks) {
    if (!group && [MEM_DMA_COUNTER_NAME, MEM_ION].includes(track.uri)) {
      workspace.removeChild(track);
      group = new GroupNode(track.displayName);
      group.headerTrackUri = track.uri;
      workspace.insertChildInOrder(group);
    } else {
      group?.insertChildInOrder(track);
    }
  }
}

function groupGlobalIostatTracks(
  workspace: Workspace,
  tag: string,
  groupName: string,
): void {
  const devMap = new Map<string, GroupNode>();

  for (const track of workspace.children) {
    if (track instanceof TrackNode && track.displayName.startsWith(tag)) {
      const name = track.displayName.split('.', 3);
      const key = name[1];

      let parentGroup = devMap.get(key);
      if (!parentGroup) {
        const group = new GroupNode(groupName);
        workspace.insertChildInOrder(group);
        devMap.set(key, group);
        parentGroup = group;
      }

      track.displayName = name[2];
      parentGroup.insertChildInOrder(track);
    }
  }
}

function groupGlobalBuddyInfoTracks(workspace: Workspace): void {
  const devMap = new Map<string, GroupNode>();

  for (const track of workspace.children) {
    if (
      track instanceof TrackNode &&
      track.displayName.startsWith(BUDDY_INFO_TAG)
    ) {
      const tokens = track.uri.split('[');
      const node = tokens[1].slice(0, -1);
      const zone = tokens[2].slice(0, -1);
      const size = tokens[3].slice(0, -1);

      const groupName = 'Buddyinfo:  Node: ' + node + ' Zone: ' + zone;
      if (!devMap.has(groupName)) {
        const group = new GroupNode(groupName);
        devMap.set(groupName, group);
        workspace.insertChildInOrder(group);
      }
      track.displayName = 'Chunk size: ' + size;
      const group = devMap.get(groupName)!;
      group.insertChildInOrder(track);
    }
  }
}

function groupFrequencyTracks(workspace: Workspace, groupName: string): void {
  const group = new GroupNode(groupName);

  for (const track of workspace.children) {
    if (!(track instanceof TrackNode)) continue;
    // Group all the frequency tracks together (except the CPU and GPU
    // frequency ones).
    if (
      track.displayName.endsWith('Frequency') &&
      !track.displayName.startsWith('Cpu') &&
      !track.displayName.startsWith('Gpu')
    ) {
      group.insertChildInOrder(track);
    }
  }

  if (group.children.length > 0) {
    workspace.insertChildInOrder(group);
  }
}

function promoteToGlobalScope(workspace: Workspace, regex: RegExp): void {
  const miscGroup = getMiscGlobalTracksGroup(workspace);
  for (const trackNode of miscGroup.children) {
    if (trackNode instanceof TrackNode && regex.test(trackNode.displayName)) {
      console.log(trackNode.displayName); // DNS
      miscGroup.removeChild(trackNode);
      trackNode.sortOrder = -10;
      workspace.insertChildInOrder(trackNode);
    }
  }
}

function groupTracksByRegex(
  workspace: Workspace,
  regex: RegExp,
  groupName: string,
): void {
  const group = new GroupNode(groupName);

  for (const track of workspace.children) {
    if (track instanceof TrackNode && regex.test(track.displayName)) {
      group.insertChildInOrder(track);
    }
  }

  if (group.children.length > 0) {
    workspace.insertChildInOrder(group);
  }
}

class AndroidSystemTrackGrouper implements PerfettoPlugin {
  async onTraceReady(ctx: PluginContextTrace): Promise<void> {
    const w = ctx.timeline.workspace;
    groupGlobalIonTracks(w);
    groupGlobalIostatTracks(w, F2FS_IOSTAT_TAG, F2FS_IOSTAT_GROUP_NAME);
    groupGlobalIostatTracks(w, F2FS_IOSTAT_LAT_TAG, F2FS_IOSTAT_LAT_GROUP_NAME);
    groupGlobalIostatTracks(w, DISK_IOSTAT_TAG, DISK_IOSTAT_GROUP_NAME);
    groupTracksByRegex(w, UFS_CMD_TAG_REGEX, UFS_CMD_TAG_GROUP);
    groupGlobalBuddyInfoTracks(w);
    groupTracksByRegex(w, KERNEL_WAKELOCK_REGEX, KERNEL_WAKELOCK_GROUP);
    groupTracksByRegex(w, NETWORK_TRACK_REGEX, NETWORK_TRACK_GROUP);
    groupTracksByRegex(w, ENTITY_RESIDENCY_REGEX, ENTITY_RESIDENCY_GROUP);
    groupTracksByRegex(w, UCLAMP_REGEX, UCLAMP_GROUP);
    groupFrequencyTracks(w, FREQUENCY_GROUP);
    groupTracksByRegex(w, POWER_RAILS_REGEX, POWER_RAILS_GROUP);
    groupTracksByRegex(w, TEMPERATURE_REGEX, TEMPERATURE_GROUP);
    groupTracksByRegex(w, IRQ_REGEX, IRQ_GROUP);
    groupTracksByRegex(w, CHROME_TRACK_REGEX, CHROME_TRACK_GROUP);

    // By default counter and global async slices gets put in the
    // "Misc global tracks" group. We want to pull some of them out an put them
    // in the global scope because they are useful to orient in the trace.
    promoteToGlobalScope(w, /^Device State.*$/);
    promoteToGlobalScope(w, /^Trace Triggers$/);
    promoteToGlobalScope(w, /^Cpu .*$/i);
    promoteToGlobalScope(w, /^Gpu .*$/i);
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.AndroidSystemTrackGrouper',
  plugin: AndroidSystemTrackGrouper,
};
