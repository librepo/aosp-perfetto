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

from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppUint32
from python.generators.trace_processor_table.public import Table

DFS_TABLE = Table(
    python_module=__file__,
    class_name="DfsTable",
    sql_name="__intrinsic_dfs",
    columns=[
        C("node_id", CppUint32()),
        C("parent_node_id", CppOptional(CppUint32())),
    ])

ZOOM_INDEX_TABLE = Table(
    python_module=__file__,
    class_name="ZoomIndexTable",
    sql_name="__intrinsic_zoom_index",
    columns=[
        C("out_id", CppUint32()),
    ])

# Keep this list sorted.
ALL_TABLES = [
    DFS_TABLE,
    ZOOM_INDEX_TABLE,
]
