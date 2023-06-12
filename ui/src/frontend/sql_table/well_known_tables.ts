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

import {SqlTableDescription} from './table';

const sliceTable: SqlTableDescription = {
  imports: ['experimental.slices'],
  name: 'experimental_slice_with_thread_and_process_info',
  columns: [
    {
      name: 'id',
      type: 'slice_id',
      displayName: 'ID',
      ts: 'ts',
      dur: 'dur',
      trackId: 'track_id',
    },
    {
      name: 'ts',
      type: 'timestamp',
      displayName: 'Timestamp',
    },
    {
      name: 'dur',
      type: 'duration',
      displayName: 'Duration',
    },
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
    {
      name: 'thread_name',
      displayName: 'Thread name',
    },
    {
      name: 'utid',
      startsHidden: true,
    },
    {
      name: 'tid',
    },
    {
      name: 'process_name',
      displayName: 'Process name',
    },
    {
      name: 'upid',
      startsHidden: true,
    },
    {
      name: 'pid',
    },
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

export class SqlTables {
  static readonly slice = sliceTable;
}
