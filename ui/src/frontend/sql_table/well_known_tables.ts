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

import {SqlTableDescription} from './table'
import {
  durationColumn,
  processColumns,
  threadColumns,
  timestampColumn
} from './table_description';

const sliceTable: SqlTableDescription = {
  imports: ['experimental.slices'],
  name: 'experimental_slice_with_thread_and_process_info',
  displayName: 'slice',
  columns: [
    {
      name: 'id',
      type: 'slice_id',
      displayName: 'ID',
      ts: 'ts',
      dur: 'dur',
      trackId: 'track_id',
    },
    timestampColumn('ts'),
    durationColumn('dur'),
    {
      name: 'thread_dur',
      type: 'thread_duration',
      displayName: 'Thread duration',
    },
    {
      name: 'category',
      displayName: 'Category',
    },
    {
      name: 'name',
      displayName: 'Name',
    },
    {
      name: 'track_id',
      startsHidden: true,
      displayName: 'Track ID',
    },
    {
      name: 'track_name',
      startsHidden: true,
      displayName: 'Track name',
    },
    ...threadColumns({utid: 'utid', tid: 'tid', threadName: 'thread_name'}),
    ...processColumns({upid: 'upid', pid: 'pid', processName: 'process_name'}),
    {
      name: 'depth',
      startsHidden: true,
      displayName: 'Depth',
    },
    {
      name: 'parent_id',
      startsHidden: true,
      displayName: 'Parent slice ID',
    },
    {
      name: 'arg_set_id',
      type: 'arg_set_id',
      startsHidden: true,
      displayName: 'Arg',
    },
  ],
};

const threadStateTable: SqlTableDescription = {
  imports: ['experimental.thread_states'],
  name: 'experimental_thread_state',
  displayName: 'thread_state',
  columns: [
    {
      name: 'id',
      type: 'thread_state_id',
      displayName: 'ID',
      ts: 'ts',
      dur: 'dur',
      utid: 'utid',
    },
    timestampColumn('ts'),
    durationColumn('dur'),
    {
      name: 'state',
      displayName: 'State',
    },
    {
      name: 'cpu',
      displayName: 'CPU',
    },
    {
      name: 'cpu_size',
      displayName: 'CPU type',
    },
    {
      name: 'blocked_function',
      displayName: 'Blocked function',
    },
    {
      name: 'priority',
      displayName: 'Priority',
    },
    {
      name: 'cpu_frequency',
      displayName: 'CPU frequency',
    },
    ...threadColumns({utid: 'utid', tid: 'tid', threadName: 'thread_name'}),
    ...processColumns({upid: 'upid', pid: 'pid', processName: 'process_name'}),
    {
      name: 'irq_context',
      displayName: 'IRQ context',
      startsHidden: true,
    },
    {
      name: 'has_migrated_cpu',
      displayName: 'Has migrated CPU',
      startsHidden: true,
    },
  ],
}

export class SqlTables {
  static readonly slice = sliceTable;
  static readonly thread_state = threadStateTable;
}