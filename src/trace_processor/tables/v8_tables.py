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
from python.generators.trace_processor_table.public import CppUint32 as CppBool
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import TableDoc
from .jit_tables import JIT_CODE_TABLE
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
        C('shared_code_range', CppOptional(CppBool())),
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

V8_JS_SCRIPT = Table(
    python_module=__file__,
    class_name='V8JsScriptTable',
    sql_name='v8_js_script',
    columns=[
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('internal_script_id', CppInt32()),
        C('script_type', CppString()),
        C('name', CppString()),
        C('source', CppOptional(CppString())),
        C('v8_js_script_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents one Javascript script
        """,
        group='v8',
        columns={
            'internal_script_id':
                """
                  Script id used by the V8 engine
                """,
            'source':
                """
                  Actual contents of the script.
                """,
        },
    ),
)

V8_WASM_SCRIPT = Table(
    python_module=__file__,
    class_name='V8WasmScriptTable',
    sql_name='v8_wasm_script',
    columns=[
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('internal_script_id', CppInt32()),
        C('url', CppString()),
        C('source', CppOptional(CppString())),
        C('v8_wasm_script_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents one WASM script
        """,
        group='v8',
        columns={
            'internal_script_id':
                """
                  Script id used by the V8 engine
                """,
            'source':
                """
                  Actual contents of the script.
                """,
        },
    ),
)

V8_JS_FUNCTION = Table(
    python_module=__file__,
    class_name='V8JsFunctionTable',
    sql_name='v8_js_function',
    columns=[
        C('name', CppString()),
        C('v8_js_script_id', CppTableId(V8_JS_SCRIPT)),
        C('is_toplevel', CppBool()),
        C('kind', CppString()),
        C('line', CppOptional(CppUint32())),
        C('column', CppOptional(CppUint32())),
        C('v8_js_function_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents a v8 Javascript function
        """,
        group='v8',
        columns={
            'v8_script_id':
                ColumnDoc(
                    doc="""
                  Script where the function is defined.
                    """,
                    joinable='v8_js_script.id',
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

V8_JS_CODE = Table(
    python_module=__file__,
    class_name='V8JsCodeTable',
    sql_name='v8_js_code',
    columns=[
        C('jit_code_id', CppOptional(CppTableId(JIT_CODE_TABLE))),
        C('v8_js_function_id', CppTableId(V8_JS_FUNCTION)),
        C('tier', CppString()),
        C('bytecode', CppOptional(CppString())),
        C('v8_js_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents a v8 code snippet for a Javascript function. A given
          function can have multiple code snippets (e.g. for different
          compilation tiers, or as the function moves around the heap)
        """,
        group='v8',
        columns={
            'jit_code_id':
                ColumnDoc(
                    doc="""
                  Set for all tiers except IGNITION.
                    """,
                    joinable='jit_code.id',
                ),
            'bytecode':
                """Set only for the IGNITION tier"""
        },
    ),
)

V8_INTERNAL_CODE = Table(
    python_module=__file__,
    class_name='V8InternalCodeTable',
    sql_name='v8_internal_code',
    columns=[
        C('jit_code_id', CppTableId(JIT_CODE_TABLE)),
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('name', CppString()),
        C('code_type', CppString()),
        C('v8_internal_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents a v8 code snippet for a v8 internal function.
        """,
        group='v8',
        columns={},
    ),
)

V8_WASM_CODE = Table(
    python_module=__file__,
    class_name='V8WasmCodeTable',
    sql_name='v8_wasm_code',
    columns=[
        C('jit_code_id', CppTableId(JIT_CODE_TABLE)),
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('v8_wasm_script_id', CppTableId(V8_WASM_SCRIPT)),
        C('name', CppString()),
        C('tier', CppString()),
        C('code_offset_in_module', CppInt32()),
        C('v8_wasm_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents the code associated to a WASM function
        """,
        group='v8',
        columns={
            'v8_wasm_script_id':
                ColumnDoc(
                    doc="""
                  Script where the function is defined.
                    """,
                    joinable='v8_wasm_script.id',
                ),
            'code_offset_in_module':
                """Offset into the WASM module where the function starts""",
        },
    ),
)

V8_REGEXP_CODE = Table(
    python_module=__file__,
    class_name='V8RegexpCodeTable',
    sql_name='v8_regexp_code',
    columns=[
        C('jit_code_id', CppTableId(JIT_CODE_TABLE)),
        C('v8_isolate_id', CppTableId(V8_ISOLATE)),
        C('pattern', CppString()),
        C('v8_regexp_code_id', Alias('id')),
    ],
    tabledoc=TableDoc(
        doc="""
          Represents the code associated to a regular expression
        """,
        group='v8',
        columns={
            'pattern':
                """The pattern the this regular expression was compiled from""",
        },
    ),
)

V8_JS_FRAME = Table(
    python_module=__file__,
    class_name='V8JsFrameTable',
    sql_name='v8_js_frame',
    columns=[
        C('frame_id', CppTableId(STACK_PROFILE_FRAME_TABLE)),
        C('v8_js_code_id', CppTableId(V8_JS_CODE)),
    ],
    tabledoc=TableDoc(doc='', group='v8', columns={}),
)

V8_INTERNAL_FRAME = Table(
    python_module=__file__,
    class_name='V8InternalFrameTable',
    sql_name='v8_internal_frame',
    columns=[
        C('frame_id', CppTableId(STACK_PROFILE_FRAME_TABLE)),
        C('v8_internal_code_id', CppTableId(V8_INTERNAL_CODE)),
    ],
    tabledoc=TableDoc(doc='', group='v8', columns={}),
)

V8_WASM_FRAME = Table(
    python_module=__file__,
    class_name='V8WasmFrameTable',
    sql_name='v8_wasm_frame',
    columns=[
        C('frame_id', CppTableId(STACK_PROFILE_FRAME_TABLE)),
        C('v8_wasm_code_id', CppTableId(V8_WASM_CODE)),
    ],
    tabledoc=TableDoc(doc='', group='v8', columns={}),
)

V8_REGEXP_FRAME = Table(
    python_module=__file__,
    class_name='V8RegexpFrameTable',
    sql_name='v8_regexp_frame',
    columns=[
        C('frame_id', CppTableId(STACK_PROFILE_FRAME_TABLE)),
        C('v8_regexp_code_id', CppTableId(V8_REGEXP_CODE)),
    ],
    tabledoc=TableDoc(doc='', group='v8', columns={}),
)


# Keep this list sorted.
ALL_TABLES = [
    V8_ISOLATE,
    V8_JS_SCRIPT,
    V8_WASM_SCRIPT,
    V8_JS_FUNCTION,
    V8_JS_CODE,
    V8_INTERNAL_CODE,
    V8_WASM_CODE,
    V8_REGEXP_CODE,
    V8_JS_FRAME,
    V8_INTERNAL_FRAME,
    V8_WASM_FRAME,
    V8_REGEXP_FRAME,
]
