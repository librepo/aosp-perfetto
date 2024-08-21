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

import {SqlTableDescription} from './table_description';
import {
  ArgSetColumnSet,
  DurationColumn,
  SliceIdColumn,
  StandardColumn,
  TimestampColumn,
} from './well_known_columns';

const sliceTable: SqlTableDescription = (() => {
  return {
    imports: ['slices.slices'],
    name: '_slice_with_thread_and_process_info',
    displayName: 'slice',
    columns: [
      new SliceIdColumn({
        sliceId: 'id',
        ts: 'ts',
        dur: 'dur',
        trackId: 'track_id',
      }),
      new TimestampColumn('ts', {title: 'Timestamp'}),
      new DurationColumn('dur', {title: 'Duration'}),
      new DurationColumn('thread_dur', {title: 'Thread duration'}),
      new StandardColumn('category', {title: 'Category'}),
      new StandardColumn('name', {title: 'Name'}),
      new StandardColumn('track_id', {title: 'Track ID', startsHidden: true}),
      new StandardColumn('thread_name', {title: 'Thread name'}),
      new StandardColumn('utid', {title: 'utid', startsHidden: true}),
      new StandardColumn('tid', {title: 'tid'}),
      new StandardColumn('process_name', {title: 'Process name'}),
      new StandardColumn('upid', {title: 'upid'}),
      new StandardColumn('pid', {title: 'pid', startsHidden: true}),
      new StandardColumn('depth', {title: 'Depth', startsHidden: true}),
      new StandardColumn('parent_id', {
        title: 'Parent slice ID',
        startsHidden: true,
      }),
      new ArgSetColumnSet('arg_set_id'),
    ],
  };
})();

const threadTable: SqlTableDescription = {
  name: 'thread',
  columns: [
    new StandardColumn('utid'),
    new StandardColumn('tid'),
    new StandardColumn('name'),
    new TimestampColumn('start_ts'),
    new TimestampColumn('end_ts'),
    new StandardColumn('upid'),
    new StandardColumn('is_main_thread'),
  ],
};

const processTable: SqlTableDescription = {
  name: 'process',
  columns: [
    new StandardColumn('upid'),
    new StandardColumn('pid'),
    new StandardColumn('name'),
    new TimestampColumn('start_ts'),
    new TimestampColumn('end_ts'),
    new StandardColumn('parent_upid'),
    new StandardColumn('uid'),
    new StandardColumn('android_appid'),
    new StandardColumn('cmdline', {startsHidden: true}),
    new StandardColumn('machine_id'),
    new ArgSetColumnSet('arg_set_id'),
  ],
};

const schedTable: SqlTableDescription = {
  name: 'sched',
  columns: [
    new StandardColumn('id'),
    new TimestampColumn('ts'),
    new DurationColumn('dur'),
    new StandardColumn('cpu'),
    new StandardColumn('utid'),
    new StandardColumn('end_state'),
    new StandardColumn('priority'),
    new StandardColumn('ucpu'),
  ],
};

const threadStateTable: SqlTableDescription = {
  name: 'thread_state',
  columns: [
    new StandardColumn('id'),
    new TimestampColumn('ts'),
    new DurationColumn('dur'),
    new StandardColumn('cpu'),
    new StandardColumn('utid'),
    new StandardColumn('state'),
    new StandardColumn('io_wait'),
    new StandardColumn('blocked_function'),
    new StandardColumn('waker_utid'),
    new StandardColumn('waker_id'),
    new StandardColumn('irq_context'),
    new StandardColumn('ucpu'),
  ],
};

export class SqlTables {
  static readonly slice = sliceTable;
  static readonly thread = threadTable;
  static readonly process = processTable;
  static readonly sched = schedTable;
  static readonly threadState = threadStateTable;
}
