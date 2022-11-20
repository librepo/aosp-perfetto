# Copyright (C) 2022 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Test."""

from python.generators.table_header.public import Column
from python.generators.table_header.public import ColumnDoc
from python.generators.table_header.public import Int64
from python.generators.table_header.public import Optional
from python.generators.table_header.public import String
from python.generators.table_header.public import Table
from python.generators.table_header.public import TableDoc
from python.generators.table_header.public import TableId
from python.generators.table_header.public import Uint32
from src.trace_processor.tables.metadata_tables import THREAD_TABLE

ANDROID_LOG_TABLE = Table(
    class_name="AndroidLogTable",
    sql_name="android_logs",
    columns=[
        Column("ts", Int64()),
        Column("utid", TableId(THREAD_TABLE)),
        Column("prio", Uint32()),
        Column("tag", Optional(String())),
        Column("msg", String()),
    ],
    tabledoc=TableDoc(
        doc='''
          Log entries from Android logcat.

          NOTE: this table is not sorted by timestamp. This is why we omit the
          sorted flag on the ts column.
        ''',
        group='Events',
        columns={
            'ts':
                'Timestamp of log entry',
            'utid':
                ColumnDoc(
                    'thread writing the log entry', joinable='thread.utid'),
            'prio':
                'Priority of the log. 3=DEBUG, 4=INFO, 5=WARN, 6=ERROR.',
            'tag':
                'Tag of the log entry.',
            'msg':
                'Content of the log entry.'
        }))

# Keep this list sorted.
ALL_TABLES = [
    ANDROID_LOG_TABLE,
]
