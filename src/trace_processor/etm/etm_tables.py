# Copyright (C) 2024 The Android Open Source Project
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
"""
Contains tables related to perf data ingestion.
"""

from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import ColumnDoc
from python.generators.trace_processor_table.public import ColumnFlag
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppString
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import CppUint32
from python.generators.trace_processor_table.public import Table

ETM_V4_CONFIGURATION = Table(
    python_module=__file__,
    class_name='EtmV4ConfigurationTable',
    sql_name='__intrinsic_etm_v4_configuration',
    columns=[
        C('set_id', CppUint32(), flags=ColumnFlag.SORTED | ColumnFlag.SET_ID),
        C('cpu', CppUint32()),
        C('cs_trace_id', CppUint32()),
        C('core_profile', CppString()),
        C('arch_version', CppString()),
        C('major_version', CppUint32()),
        C('minor_version', CppUint32()),
        C('max_speculation_depth', CppUint32()),
        C('bool_flags', CppInt64()),
    ],
)

ETM_V4_STREAM = Table(
    python_module=__file__,
    class_name='EtmV4StreamTable',
    sql_name='__intrinsic_etm_v4_stream',
    columns=[
        C('configuration_id', CppTableId(ETM_V4_CONFIGURATION)),
        C('trace_set_id', CppUint32()),
    ],
)

ETM_V4_TRACE = Table(
    python_module=__file__,
    class_name='EtmV4TraceTable',
    sql_name='__intrinsic_etm_v4_trace',
    columns=[
        C('etm_stream_id', CppTableId(ETM_V4_STREAM)),
        C('set_id', CppUint32(), flags=ColumnFlag.SORTED | ColumnFlag.SET_ID),
        C('start_ts', CppOptional(CppInt64())),
        C('size', CppInt64()),
    ],
)

ETM_V4_SYNCED_TRACE = Table(
    python_module=__file__,
    class_name='EtmV4SyncPointTable',
    sql_name='__intrinsic_etm_v4_sync_point',
    columns=[
        C('etm_v4_trace_id', CppTableId(ETM_V4_TRACE)),
        C('trace_set_id',
          CppUint32(),
          flags=ColumnFlag.SORTED | ColumnFlag.SET_ID),
        C('trace_index', CppUint32()),
    ],
)

ALL_TABLES = [
    ETM_V4_CONFIGURATION, ETM_V4_TRACE, ETM_V4_STREAM, ETM_V4_SYNCED_TRACE
]
