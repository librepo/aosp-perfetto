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

from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppSelfTableId
from python.generators.trace_processor_table.public import CppString
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import TableDoc
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import CppUint32

from src.trace_processor.tables.track_tables import TRACK_TABLE

SURFACE_FLINGER_LAYERS_SNAPSHOT_TABLE = Table(
    class_name='SurfaceFlingerLayersSnapshotTable',
    sql_name='surfaceflinger_layers_snapshot',
    columns=[
        C('timestamp', CppInt64()),
        C('vsyncid', CppInt64()),
        C('arg_set_id', CppUint32()),
    ],
    #TODO: complete doc
    tabledoc=TableDoc(
        doc='''''',
        group='SurfaceFlinger layers snapshot',
        columns={
            'timestamp': '''''',
            'vsyncid': '''''',
            'arg_set_id': '''''',
        }))

# Keep this list sorted.
ALL_TABLES = [
    SURFACE_FLINGER_LAYERS_SNAPSHOT_TABLE,
]
