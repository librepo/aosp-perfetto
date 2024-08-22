# Copyright (C) 2024 The Android Open Source Project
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
"""Contains the event information table for suspend / resume slices."""

from python.generators.trace_processor_table.public import Column as C
from python.generators.trace_processor_table.public import ColumnFlag
from python.generators.trace_processor_table.public import CppInt64
from python.generators.trace_processor_table.public import CppOptional
from python.generators.trace_processor_table.public import CppString
from python.generators.trace_processor_table.public import Table
from python.generators.trace_processor_table.public import TableDoc
from python.generators.trace_processor_table.public import CppTableId
from python.generators.trace_processor_table.public import CppUint32

from src.trace_processor.tables.track_tables import TRACK_TABLE
from src.trace_processor.tables.slice_tables import SLICE_TABLE

SUSPEND_RESUME_EVENT_TABLE = Table(
    python_module=__file__,
    class_name='SuspendResumeEventTable',
    sql_name='__intrinsic_suspend_resume_event',
    columns=[
        C('ts', CppInt64(), flags=ColumnFlag.SORTED),
        C('dur', CppInt64()),
        C('utid', CppUint32()),
        C('track_id', CppTableId(TRACK_TABLE)),
        C('event_type', CppString()),
        C('slice_id', CppTableId(SLICE_TABLE)),
        C('device_name', CppOptional(CppString())),
        C('driver_name', CppOptional(CppString())),
        C('callback_phase', CppOptional(CppString())),
    ],
    tabledoc=TableDoc(
        doc='''
          This table holds information for suspend / resume latency slices.
          This data is collected when the Linux "ftrace" data source is
          used with any / all of "power/suspend_resume",
          "power/dpm_callback_start" and "power/dpm_callback_end" events
          enabled.
        ''',
        group='Events',
        columns={
            'ts':
                '''
                  The timestamp at the start of the event (in nanoseconds).
                ''',
            'dur':
                '''The duration of the event (in nanoseconds).''',
            'utid':
                '''
                  The unique id for the thread running the event in the trace.
                ''',
            'track_id':
                '''
                  The id of the track the slice corresponding to this event is
                  located on.
                ''',
            'event_type':
                '''
                  Denotes whether the event is a main kernel suspend event or
                  a device power management (PM) callback.
                ''',
            'slice_id':
                '''
                  The id of the slice corresponding to this event in the slice
                  table.
                ''',
            'device_name':
                '''
                  The name of the linux device corresponding to the event, if
                  the event is a device PM callback. A linux device is anything
                  managed by a linux driver.
                ''',
            'driver_name':
                '''
                  The name of the linux driver running the event, if the event
                  is a device PM callback.
                ''',
            'callback_phase':
                '''
                  The suspend / resume phase corresponding to the event, if the
                  event is a device PM callback.
                ''',
        }))

# Keep this list sorted.
ALL_TABLES = [
    SUSPEND_RESUME_EVENT_TABLE,
]