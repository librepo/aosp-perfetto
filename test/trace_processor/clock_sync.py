#!/usr/bin/python
# Copyright (C) 2019 The Android Open Source Project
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

# This synthetic trace tests the clock-sync logic. It synthesizes a trace with
# (i) builtin clocks, (ii) custom global clocks, (iii) sequence-scoped clocks.

import synth_common
from synth_common import CLONE_THREAD
from os import sys, path

sys.path.append(path.dirname(path.dirname(path.abspath(__file__))))

CLOCK_BOOTTIME = 6
CLOCK_REALTIME = 1
CUSTOM_GLOBAL_CLK1 = 128
CUSTOM_GLOBAL_CLK2 = 129
SEQ_CLOCK1 = 64


trace = synth_common.create_trace()

# CLOCK_BOOTTIME is the default trace-time.
trace.add_gpu_counter(ts=5, clock_id=CLOCK_BOOTTIME, counter_id=42, value=3)

# Use a global built-in clock.
trace.add_clock_snapshot(clocks={CLOCK_REALTIME: 1, CLOCK_BOOTTIME: 101})
trace.add_gpu_counter(ts=5, clock_id=CLOCK_REALTIME, counter_id=42, value=5)

# Use two global custom clocks. We sync them as follows:
# BOOTTIME = CUSTOM_GLOBAL_CLK1 + 1000
# CUSTOM_GLOBAL_CLK1 = CUSTOM_GLOBAL_CLK2 + 1
# Hence, recursively:
# BOOTTIME = CUSTOM_GLOBAL_CLK2 + 1000 + 1
trace.add_clock_snapshot(clocks={CUSTOM_GLOBAL_CLK1: 10, CLOCK_BOOTTIME: 1010})
trace.add_clock_snapshot(clocks={CUSTOM_GLOBAL_CLK1: 10, CUSTOM_GLOBAL_CLK2: 9})

trace.add_gpu_counter(ts=1, clock_id=CUSTOM_GLOBAL_CLK1, counter_id=42, value=7)
trace.add_gpu_counter(ts=1, clock_id=CUSTOM_GLOBAL_CLK2, counter_id=42, value=9)

# Use a sequence-scoped clock on two different sequences.
trace.add_clock_snapshot(
    clocks={SEQ_CLOCK1: 11, CLOCK_BOOTTIME: 4011}, seq_id=3)
trace.add_clock_snapshot(
    clocks={SEQ_CLOCK1: 11, CLOCK_BOOTTIME: 5011}, seq_id=2)

trace.add_gpu_counter(ts=1, clock_id=SEQ_CLOCK1,
                      counter_id=42, value=11, seq_id=2)
trace.add_gpu_counter(ts=1, clock_id=SEQ_CLOCK1,
                      counter_id=42, value=13, seq_id=3)

print(trace.trace.SerializeToString())
