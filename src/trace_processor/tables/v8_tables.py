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
"""Contains tables related to the v8 (Javasrcript Engine) Datasource.

These tables are WIP, the schema is not stable and you should not rely on them
for any serious business just yet""
"""

from python.generators.trace_processor_table.public import Alias
from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import ColumnDoc
from python.generators.trace_processor_table.public import ColumnFlag
from python.generators.trace_processor_table.public import CppInt32
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppString
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import CppUint32
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import TableDoc
from .profiler_tables import STACK_PROFILE_FRAME_TABLE

V8_ISOLATE = Table(
    python_module=__file__,
    class_name='V8IsolateTable',
    sql_name='v8_isolate',
    columns=[
        C('upid', CppUint32()),
        C('internal_isolate_id', CppInt32()),
        C('embedded_blob_code_start_address', CppInt64()),
        C('embedded_blob_code_size', CppInt64()),
        C('code_range_base_address', CppOptional(CppInt64())),
        C('code_range_size', CppOptional(CppInt64())),
        C('embedded_blob_code_copy_start_address', CppOptional(CppInt64())),
        C('v8_isolate_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents one Isolate instance
        """,
        group='v8',
        columns={
            'upid':
                """
                  Process the isolate was created in.
                """,
            'embedded_blob_code_start_address':
                """
                  Absolute start address of the embedded code blob.
                """,
            'embedded_blob_code_size':
                """
                  Size in bytes of the embedded code blob.
                """,
            'code_range_base_address':
                """
                  If this Isolate defines a CodeRange its base address is stored
                  here
                """,
            'code_range_size':
                """
                   If this Isolate defines a CodeRange its size is stored here
                """,
            'embedded_blob_code_copy_start_address':
                """
                   Used when short builtin calls are enabled, where embedded
                   builtins are copied into the CodeRange so calls can be
                   nearer.
                """,
        },
    ),
)

V8_SCRIPT = Table(
    python_module=__file__,
    class_name='V8ScriptTable',
    sql_name='v8_script',
    columns=[
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('internal_script_id', CppInt32()),
        C('name', CppString()),
        C('kind', CppString()),
        C('source', CppOptional(CppString())),
        C('v8_script_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents one v8 script (e.g. JS file)
        """,
        group='v8',
        columns={
            'name':
                """
                  Script name
                """,
            'kind':
                """Script kind""",
            'source':
                """
                  Actual contents of the script.
                """,
        },
    ),
)

V8_FUNCTION = Table(
    python_module=__file__,
    class_name='V8FunctionTable',
    sql_name='v8_function',
    columns=[
        C('name', CppString()),
        C('kind', CppString()),
        C('v8_script_id', CppOptional(CppTableId(V8_SCRIPT))),
        C('line', CppOptional(CppUint32())),
        C('column', CppOptional(CppUint32())),
        C('v8_function_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents a v8 function
        """,
        group='v8',
        columns={
            'name':
                """
                  Function name
                """,
            'kind':
                """Function kind""",
            'v8_script_id':
                ColumnDoc(
                    doc="""
                  Script where the function is defined. Might be null e.g. for
                  builtin functions.
                    """,
                    joinable='v8_script.id',
                ),
            'line':
                """Line in script where function is defined. Starts at 1""",
            'column':
                """
                Column in script where function is defined. Starts at 1
                """,
        },
    ),
)

V8_CODE = Table(
    python_module=__file__,
    class_name='V8CodeTable',
    sql_name='v8_code',
    columns=[
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('create_ts', CppInt64()),
        C('max_delete_ts', CppOptional(CppInt64())),
        C('kind', CppString()),
        C('v8_function_id', CppTableId(V8_FUNCTION)),
        C('v8_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents a v8 code snippet
        """,
        group='v8',
        columns={
            'v8_isolate_id':
                ColumnDoc(
                    doc="""
                  Isolate this snippet belongs to
                    """,
                    joinable='v8_isolate.id',
                ),
            'create_ts':
                """Time this code was created / allocated""",
            'max_delete_ts':
                ("""Time this code was destroyed / deallocated. This is an upper
                bound, as we can only detect deletions indirectly when new code
                is allocated overlapping existing one.
                """),
            'kind':
                """Code kind""",
            'v8_function_id':
                ColumnDoc(
                    doc="""
                  If this is the code for a v8 function this column will point
                  to it.
                    """,
                    joinable='v8_function.id',
                ),
        },
    ),
)

V8_CODE_DATA = Table(
    python_module=__file__,
    class_name='V8CodeDataTable',
    sql_name='v8_code_data',
    columns=[
        C('v8_code_id', CppTableId(V8_CODE)),
        C('create_ts', CppInt64()),
        C('max_delete_ts', CppOptional(CppInt64())),
        C('instruction_start', CppInt64()),
        C('instruction_size', CppInt64()),
        C('instructions', CppOptional(CppString())),
    ],
    tabledoc=TableDoc(
        doc="""
            Contains the actual instructions for V8 code objects.
        """,
        group='v8',
        columns={
            'v8_code_id':
                ColumnDoc(
                    doc="""
                  The associated Code object
                    """,
                    joinable='v8_code.id',
                ),
            'create_ts':
                """Time the instructions were created / allocated""",
            'max_delete_ts':
                """
                Time the instructions were destroyed / deallocated / moved. This
                is an upper bound, as we can only detect deletions indirectly
                when new code is allocated overlapping existing one. 
                """,
            'instruction_start':
                """Start address of the instructions""",
            'instruction_size':
                """Length in bytes of the instructions""",
            'instructions':
                """Actual machine code""",
        },
    ),
)

V8_STACK_FRAME = Table(
    python_module=__file__,
    class_name='V8StackFrameTable',
    sql_name='v8_stack_frame',
    columns=[
        C('stack_profile_frame_id', CppTableId(STACK_PROFILE_FRAME_TABLE)),
        C('v8_code_data_id', CppTableId(V8_CODE_DATA)),
    ],
    tabledoc=TableDoc(
        doc="""
          A v8 frame on the callstack. This is a location in a program.
        """,
        group='v8',
        columns={
            'stack_profile_frame_id':
                ColumnDoc(
                    doc='',
                    joinable='stack_profile_frame.id',
                ),
            'v8_code_data_id':
                ColumnDoc(
                    doc="""
                  Links to the code for the function this frame is for.
                    """,
                    joinable='v8_code_data.id',
                ),
        },
    ),
)

# Keep this list sorted.
ALL_TABLES = [
    V8_CODE,
    V8_FUNCTION,
    V8_CODE_DATA,
    V8_ISOLATE,
    V8_SCRIPT,
    V8_STACK_FRAME,
]
