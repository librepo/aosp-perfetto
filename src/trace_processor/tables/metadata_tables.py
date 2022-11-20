# Copyright (C) 2022 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the 'License');
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an 'AS IS' BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
'''Test.'''

from python.generators.table_header.column import Column
from python.generators.table_header.column import ColumnDoc
from python.generators.table_header.column import String
from python.generators.table_header.column import Int64
from python.generators.table_header.column import Uint32
from python.generators.table_header.column import Optional
from python.generators.table_header.table import Table
from python.generators.table_header.table import TableDoc
from python.generators.table_header.table import TableId
from python.generators.table_header.table import SelfTableId

PROCESS_TABLE = Table(
    class_name='ProcessTable',
    sql_name='internal_process',
    columns=[
        Column('pid', Uint32()),
        Column('name', Optional(String())),
        Column('start_ts', Optional(Int64())),
        Column('end_ts', Optional(Int64())),
        Column('parent_upid', Optional(SelfTableId())),
        Column('uid', Optional(Uint32())),
        Column('android_appid', Optional(Uint32())),
        Column('cmdline', Optional(String())),
        Column('arg_set_id', Uint32()),
    ],
    tabledoc=TableDoc(
        table='Contains information of processes seen during the trace',
        table_name='process',
        columns={
            'upid':
                ColumnDoc('''
                   Unique process id. This is != the OS pid. This is a
                   monotonic number associated to each process. The OS process
                   id (pid) cannot be used as primary key because tids and pids
                   are recycled by most kernels.
                '''),
            'pid':
                ColumnDoc('''
                  The OS id for this process. Note: this is *not* unique
                  over the lifetime of the trace so cannot be used as a
                  primary key. Use |upid| instead.
                '''),
            'name':
                ColumnDoc('''
                  The name of the process. Can be populated from many sources
                  (e.g. ftrace, /proc scraping, track event etc).
                '''),
            'start_ts':
                ColumnDoc('''
                  The start timestamp of this process (if known). Is null
                  in most cases unless a process creation event is enabled
                  (e.g. task_newtask ftrace event on Linux/Android).
                '''),
            'end_ts':
                ColumnDoc('''
                  The end timestamp of this process (if known). Is null in
                  most cases unless a process destruction event is enabled
                  (e.g. sched_process_free ftrace event on Linux/Android).
                '''),
            'parent_upid':
                ColumnDoc('''
                  The upid of the process which caused this process to be
                  spawned.
                '''),
            'uid':
                ColumnDoc(
                    'The Unix user id of the process.',
                    joinable='package_list.uid'),
            'android_appid':
                ColumnDoc('Android appid of this process.'),
            'cmdline':
                ColumnDoc('/proc/cmdline for this process.'),
            'arg_set_id':
                ColumnDoc(
                    'Extra args for this process.', joinable='args.arg_set_id'),
        }))

THREAD_TABLE = Table(
    class_name='ThreadTable',
    sql_name='internal_thread',
    columns=[
        Column('tid', Uint32()),
        Column('name', Optional(String())),
        Column('start_ts', Optional(Int64())),
        Column('end_ts', Optional(Int64())),
        Column('upid', Optional(TableId(PROCESS_TABLE))),
        Column('is_main_thread', Optional(Uint32())),
    ],
    tabledoc=TableDoc(
        table='Contains information of threads seen during the trace',
        table_name='thread',
        columns={
            'utid':
                ColumnDoc('''
                  Unique thread id. This is != the OS tid. This is a monotonic
                  number associated to each thread. The OS thread id (tid)
                  cannot be used as primary key because tids and pids are
                  recycled by most kernels.
                '''),
            'tid':
                ColumnDoc('''
                  The OS id for this thread. Note: this is *not* unique over the
                  lifetime of the trace so cannot be used as a primary key. Use
                  |utid| instead.
                '''),
            'name':
                ColumnDoc('''
                  The name of the thread. Can be populated from many sources
                  (e.g. ftrace, /proc scraping, track event etc).
                '''),
            'start_ts':
                ColumnDoc('''
                  The start timestamp of this thread (if known). Is null in most
                  cases unless a thread creation event is enabled (e.g.
                  task_newtask ftrace event on Linux/Android).
                '''),
            'end_ts':
                ColumnDoc('''
                  The end timestamp of this thread (if known). Is null in most
                  cases unless a thread destruction event is enabled (e.g.
                  sched_process_free ftrace event on Linux/Android).
                '''),
            'upid':
                ColumnDoc('The process hosting this thread.'),
            'is_main_thread':
                ColumnDoc('''
                  Boolean indicating if this thread is the main thread
                  in the process.
                ''')
        }))

# Keep this list sorted.
ALL_TABLES = [
    THREAD_TABLE,
    PROCESS_TABLE,
]
