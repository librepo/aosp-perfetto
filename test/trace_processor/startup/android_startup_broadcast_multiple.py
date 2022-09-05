#!/usr/bin/env python3
# Copyright (C) 2018 The Android Open Source Project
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

from os import sys

import synth_common

trace = synth_common.create_trace()
trace.add_packet()
trace.add_process(1, 0, 'init')
trace.add_process(2, 1, 'system_server')
trace.add_process(3, 1, 'com.google.android.calendar', 10003)

trace.add_package_list(
    ts=1, name='com.google.android.calendar', uid=10003, version_code=123)

trace.add_ftrace_packet(cpu=0)

trace.add_atrace_async_begin(ts=100, tid=2, pid=2, buf='launchingActivity#1')
trace.add_atrace_async_end(ts=200, tid=2, pid=2, buf='launchingActivity#1')

trace.add_atrace_begin(
    ts=105,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=106, tid=1, pid=1)

trace.add_atrace_begin(
    ts=107,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=108, tid=1, pid=1)

trace.add_atrace_begin(
    ts=109,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=110, tid=1, pid=1)

trace.add_atrace_begin(
    ts=111,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=112, tid=1, pid=1)

trace.add_atrace_begin(
    ts=113,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=114, tid=1, pid=1)

trace.add_atrace_begin(
    ts=115,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=116, tid=1, pid=1)

trace.add_atrace_begin(
    ts=117,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=118, tid=1, pid=1)

trace.add_atrace_begin(
    ts=119,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=120, tid=1, pid=1)

trace.add_atrace_begin(
    ts=121,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=122, tid=1, pid=1)

trace.add_atrace_begin(
    ts=123,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=124, tid=1, pid=1)

trace.add_atrace_begin(
    ts=125,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=126, tid=1, pid=1)

trace.add_atrace_begin(
    ts=127,
    tid=1,
    pid=1,
    buf='Broadcast dispatched from android (2005:system/1000) x')
trace.add_atrace_end(ts=128, tid=1, pid=1)

trace.add_atrace_begin(ts=130, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=131, tid=2, pid=2)

trace.add_atrace_begin(ts=132, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=133, tid=2, pid=2)

trace.add_atrace_begin(ts=134, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=135, tid=2, pid=2)

trace.add_atrace_begin(ts=136, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=137, tid=2, pid=2)

trace.add_atrace_begin(ts=138, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=139, tid=2, pid=2)

trace.add_atrace_begin(ts=140, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=141, tid=2, pid=2)

trace.add_atrace_begin(ts=142, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=143, tid=2, pid=2)

trace.add_atrace_begin(ts=144, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=145, tid=2, pid=2)

trace.add_atrace_begin(ts=146, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=147, tid=2, pid=2)

trace.add_atrace_begin(ts=148, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=149, tid=2, pid=2)

trace.add_atrace_begin(ts=150, tid=2, pid=2, buf='broadcastReceiveReg: x')
trace.add_atrace_end(ts=151, tid=2, pid=2)

trace.add_atrace_instant(
    ts=201,
    tid=2,
    pid=2,
    buf='launchingActivity#1:completed:com.google.android.calendar')

sys.stdout.buffer.write(trace.trace.SerializeToString())
