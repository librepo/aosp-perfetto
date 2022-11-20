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

from python.generators.table_header.column import Column
from python.generators.table_header.column import String
from python.generators.table_header.column import Int64
from python.generators.table_header.column import Uint32
from python.generators.table_header.column import Optional
from python.generators.table_header.table import TableDoc
from python.generators.table_header.table import Table
from python.generators.table_header.table import TableId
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
        table='Android logs',
        columns={
            'ts': 'Timestamp of the log message',
            'utid': 'Unique id for the thread emitting the log message',
            'prio': 'Priority of the log message',
            'tag': 'Tag of the log message',
            'msg': 'Contents of the log message'
        }))

# Keep this list sorted.
ALL_TABLES = [
    ANDROID_LOG_TABLE,
]
