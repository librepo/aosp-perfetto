#!/usr/bin/env python3
# Copyright (C) 2021 The Android Open Source Project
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

# This synthetic trace tests handling of the mm_id field in the rss_stat
# event when mm_structs are reused on process death.

from os import sys, path

import synth_common

trace = synth_common.create_trace()


trace.add_packet()

trace.add_process(pid=10, ppid=0, cmdline="process")
trace.add_thread(tid=11, tgid=10, cmdline="decon0_kthread", name="decon0_kthread")

trace.add_ftrace_packet(cpu=1)

trace.add_atrace_counter(ts=1_000_000, tid=11, pid=10, buf='dpu_vote_clock', cnt=200000)
trace.add_atrace_counter(ts=2_000_000, tid=11, pid=10, buf='dpu_vote_avg_bw', cnt=210000)
trace.add_atrace_counter(ts=3_000_000, tid=11, pid=10, buf='dpu_vote_peak_bw', cnt=210000)

trace.add_atrace_counter(ts=4_000_000, tid=11, pid=10, buf='dpu_vote_clock', cnt=210000)
trace.add_atrace_counter(ts=5_000_000, tid=11, pid=10, buf='dpu_vote_avg_bw', cnt=210000)
trace.add_atrace_counter(ts=6_000_000, tid=11, pid=10, buf='dpu_vote_peak_bw', cnt=200000)

trace.add_atrace_counter(ts=7_000_000, tid=11, pid=10, buf='dpu_vote_clock', cnt=210000)
trace.add_atrace_counter(ts=8_000_000, tid=11, pid=10, buf='dpu_vote_avg_bw', cnt=210000)
trace.add_atrace_counter(ts=8_999_999, tid=11, pid=10, buf='dpu_vote_peak_bw', cnt=200000)

sys.stdout.buffer.write(trace.trace.SerializeToString())
