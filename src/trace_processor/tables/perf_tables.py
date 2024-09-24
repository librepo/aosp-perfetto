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

"""

from python.generators.trace_processor_table.public import Alias
from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppString
from python.generators.trace_processor_table.public import CppUint32
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import ColumnFlag
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import TableDoc
from .profiler_tables import STACK_PROFILE_FRAME_TABLE
from .metadata_tables import THREAD_TABLE

SPE_RECORD_TABLE = Table(
    python_module=__file__,
    class_name='SpeRecordTable',
    sql_name='__intrinsic_spe_record',
    columns=[
        C('ts', CppInt64(), ColumnFlag.SORTED),
        C('utid', CppOptional(CppTableId(THREAD_TABLE))),
        C('exception_level', CppString()),
        C('instruction_frame_id',
          CppOptional(CppTableId(STACK_PROFILE_FRAME_TABLE))),
        C('operation', CppString()),
        C('data_virtual_address', CppInt64()),
        C('data_physical_address', CppInt64()),
        C('total_latency', CppUint32()),
        C('issue_latency', CppUint32()),
        C('translation_latency', CppUint32()),
        C('events_bitmask', CppInt64()),
        C('data_source', CppString()),
    ],
    tabledoc=TableDoc(
        doc="""
        """,
        group='perf',
        columns={},
    ),
)

# Keep this list sorted.
ALL_TABLES = [SPE_RECORD_TABLE]
