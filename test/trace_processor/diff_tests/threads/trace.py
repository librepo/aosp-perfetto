#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License a
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from os import sys

import synth_common

from synth_common import ms_to_ns

trace = synth_common.create_trace()

process_track1 = 1
process_track2 = 2
thread_track1 = 1
thread_track2 = 2

pid = 3
tid = 4

trace.add_process_track_descriptor(
    process_track1, pid=pid, process_name="Process1")
trace.add_process_track_descriptor(
    process_track2, pid=pid, process_name="Process2")

trace.add_thread_track_descriptor(
    process_track1, thread_track1, tid=tid, pid=pid, thread_name="Thread1")
trace.add_thread_track_descriptor(
    process_track2, thread_track2, tid=tid, pid=pid, thread_name="Thread2")

sys.stdout.buffer.write(trace.trace.SerializeToString())
