#!/usr/bin/env python3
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

from os import sys, path

import synth_common

PROCESS_A_NAME = 'test_process_a'
PROCESS_A_PID = 1
PROCESS_A_PPID = 2
PROCESS_A_TID = 3

trace = synth_common.create_trace()
trace.add_packet()
trace.add_process(PROCESS_A_PID, PROCESS_A_PPID, PROCESS_A_NAME)
trace.add_thread(PROCESS_A_TID, PROCESS_A_PID, cmdline='p1')
trace.add_ftrace_packet(cpu=0)


# process_track1 = 1234
# trace.add_chrome_process_track_descriptor(process_track1, process_pid1)

trace.add_track_event_slice(
    "DisplayPowerController#updatePowerState",
    0,
    5000000,
    trusted_sequence_id=1)

trace.add_track_event_slice(
    "DisplayPowerController#updatePowerState",
    0,
    3000000,
    trusted_sequence_id=1)


sys.stdout.buffer.write(trace.trace.SerializeToString())