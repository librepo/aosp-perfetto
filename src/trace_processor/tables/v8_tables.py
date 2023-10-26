# Copyright (C) 2023 The Android Open Source Project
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

from python.generators.trace_processor_table.public import Alias
from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import ColumnFlag
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import TableDoc
from python.generators.trace_processor_table.public import CppUint32
from python.generators.trace_processor_table.public import CppString
from .profiler_tables import SYMBOL_TABLE
from .profiler_tables import STACK_PROFILE_MAPPING_TABLE
from .profiler_tables import STACK_PROFILE_FRAME_TABLE

V8_MAPPING = Table(
    python_module=__file__,
    class_name='V8MappingTable',
    sql_name='v8_mapping',
    columns=[],
    parent=STACK_PROFILE_MAPPING_TABLE,
    tabledoc=TableDoc(doc='V8 Mapping', group='V8', columns={}))

V8_ISOLATE = Table(
    python_module=__file__,
    class_name='V8IsolateTable',
    sql_name='v8_isolate',
    columns=[
        C('upid', CppUint32()),
        C('code_mapping_id', CppTableId(STACK_PROFILE_MAPPING_TABLE)),
    ],
    tabledoc=TableDoc(doc='V8 Isolate', group='V8', columns={}))

V8_SCRIPT = Table(
    python_module=__file__,
    class_name='V8ScriptTable',
    sql_name='v8_script',
    columns=[C('name', CppString()),
             C('v8_script_id', Alias('id'))],
    tabledoc=TableDoc(doc='V8 Script', group='V8', columns={}))

V8_FUNCTION = Table(
    python_module=__file__,
    class_name='V8FunctionTable',
    sql_name='v8_function',
    columns=[
        C('name', CppString()),
        C('v8_script_id', CppOptional(CppTableId(V8_SCRIPT))),
        C('line', CppOptional(CppUint32())),
        C('column', CppOptional(CppUint32())),
        C('v8_function_id', Alias('id')),
    ],
    tabledoc=TableDoc(doc='V8 FunctionInfo', group='V8', columns={}))

V8_CODE = Table(
    python_module=__file__,
    class_name='V8CodeTable',
    sql_name='v8_code',
    columns=[
        C('create_ts', CppInt64()),
        C('delete_ts', CppOptional(CppInt64())),
        C('kind', CppString()),
        C('start', CppInt64()),
        C('size', CppInt64()),
        C('native_code', CppOptional(CppString())),
        C('v8_function_id', CppOptional(CppTableId(V8_FUNCTION))),
        C('v8_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(doc='V8 Code', group='V8', columns={}))

V8_STACK_FRAME = Table(
    python_module=__file__,
    class_name='V8StackFrameTable',
    sql_name='v8_stack_frame',
    columns=[
        C('v8_code_id', CppOptional(CppTableId(V8_CODE))),
    ],
    parent=STACK_PROFILE_FRAME_TABLE,
    tabledoc=TableDoc(doc='V8 Stack Frame', group='V8', columns={}))

# Keep this list sorted.
ALL_TABLES = [
    V8_CODE, V8_FUNCTION, V8_ISOLATE, V8_MAPPING, V8_SCRIPT, V8_STACK_FRAME
]
