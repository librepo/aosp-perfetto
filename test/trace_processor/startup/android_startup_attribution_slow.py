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

from os import sys, path

import synth_common

def to_s(ts):
  return ts * 1000 * 1000 * 1000

APP_PID = 3
APP_TID = APP_PID
SECOND_APP_TID = 3
JIT_TID = 4
GC_TID = 5
GC2_TID = 6
BINDER_TID = 7
FONTS_TID = 8
SYSTEM_SERVER_PID = 2
SYSTEM_SERVER_TID = 2
LAUNCH_START_TS = 100
LAUNCH_END_TS = 10**9

trace = synth_common.create_trace()
trace.add_packet()
trace.add_process(1, 0, 'init')
trace.add_process(SYSTEM_SERVER_PID, 1, 'system_server')
trace.add_process(APP_PID, 1, 'com.some.app', uid=10001)
trace.add_thread(tid=SECOND_APP_TID, tgid=APP_PID, cmdline='second_thread')
trace.add_thread(
    tid=JIT_TID,
    tgid=APP_PID,
    cmdline='Jit thread pool',
    name='Jit thread pool')
trace.add_thread(
    tid=GC_TID, tgid=APP_PID, cmdline='HeapTaskDaemon', name='HeapTaskDaemon')
trace.add_thread(
    tid=GC2_TID, tgid=APP_PID, cmdline='HeapTaskDaemon', name='HeapTaskDaemon')
trace.add_thread(tid=BINDER_TID, tgid=APP_PID, cmdline='Binder', name='Binder')
trace.add_thread(tid=FONTS_TID, tgid=APP_PID, cmdline='fonts', name='fonts')

trace.add_package_list(ts=to_s(99), name='com.some.app', uid=10001, version_code=123)

trace.add_ftrace_packet(cpu=0)
# Start intent.
trace.add_atrace_begin(
    ts=to_s(LAUNCH_START_TS),
    pid=SYSTEM_SERVER_PID,
    tid=SYSTEM_SERVER_TID,
    buf='MetricsLogger:launchObserverNotifyIntentStarted')
trace.add_atrace_end(
    ts=to_s(LAUNCH_START_TS + 1), tid=SYSTEM_SERVER_TID, pid=SYSTEM_SERVER_PID)

# System server launching the app.
trace.add_atrace_async_begin(
    ts=to_s(LAUNCH_START_TS + 2),
    pid=SYSTEM_SERVER_PID,
    tid=SYSTEM_SERVER_TID,
    buf='launching: com.some.app')

# Emulate a hot start (and therefore that we only see activityResume).
trace.add_atrace_begin(ts=to_s(125), tid=APP_TID, pid=APP_PID, buf='activityResume')
trace.add_atrace_end(ts=to_s(130), tid=APP_TID, pid=APP_PID)

# OpenDex slices within the startup.
trace.add_atrace_begin(
    ts=to_s(150), pid=APP_PID, tid=APP_TID, buf='OpenDexFilesFromOat(something)')
trace.add_atrace_end(ts=to_s(165), pid=APP_PID, tid=APP_TID)

trace.add_atrace_begin(
    ts=to_s(170), pid=APP_PID, tid=APP_TID, buf='OpenDexFilesFromOat(something else)')
trace.add_atrace_end(ts=to_s(175), pid=APP_PID, tid=APP_TID)

# OpenDex slice outside the startup.
trace.add_atrace_begin(
    ts=to_s(5), pid=APP_PID, tid=APP_TID, buf='OpenDexFilesFromOat(nothing)')
trace.add_atrace_end(ts=to_s(35), pid=APP_PID, tid=APP_TID)

trace.add_atrace_async_end(
    ts=to_s(LAUNCH_END_TS),
    tid=SYSTEM_SERVER_TID,
    pid=SYSTEM_SERVER_PID,
    buf='launching: com.some.app')

# VerifyClass slices within the startup.
trace.add_atrace_begin(ts=to_s(250), pid=APP_PID, tid=APP_TID, buf='VerifyClass vr')
trace.add_atrace_end(ts=to_s(265), pid=APP_PID, tid=APP_TID)

trace.add_atrace_begin(ts=to_s(270), pid=APP_PID, tid=APP_TID, buf='VerifyClass dl')
trace.add_atrace_end(ts=to_s(275), pid=APP_PID, tid=APP_TID)

# VerifyClass slice outside the startup.
trace.add_atrace_begin(ts=to_s(55), pid=APP_PID, tid=APP_TID, buf='VerifyClass xf')
trace.add_atrace_end(ts=to_s(65), pid=APP_PID, tid=APP_TID)

# VerifyClass slice on a different thread, overlapping with the other slices.
trace.add_atrace_begin(
    ts=to_s(260), pid=APP_PID, tid=SECOND_APP_TID, buf='VerifyClass vp')
trace.add_atrace_end(ts=to_s(280), pid=APP_PID, tid=SECOND_APP_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(100), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(101), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(102), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(103), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(104), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(105), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(106), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(107), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(108), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(109), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(110), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(111), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(112), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(113), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(114), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(115), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(116), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(117), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(118), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(119), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(120), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(121), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(122), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(123), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(124), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(125), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(126), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(127), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(128), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(129), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(130), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(131), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(132), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(133), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(134), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(135), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(136), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(137), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(138), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(139), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(140), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(141), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(142), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(143), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(144), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(145), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(146), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(147), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(148), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(149), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(150), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(151), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(152), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(153), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(154), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(155), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(156), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(157), pid=APP_PID, tid=JIT_TID)

# JIT compilation slices
trace.add_atrace_begin(
    ts=to_s(158), pid=APP_PID, tid=JIT_TID, buf='JIT compiling someting')
trace.add_atrace_end(ts=to_s(159), pid=APP_PID, tid=JIT_TID)

trace.add_sched(ts=to_s(155), prev_pid=0, next_pid=JIT_TID)
trace.add_sched(ts=to_s(165), prev_pid=JIT_TID, next_pid=0)

trace.add_atrace_begin(
    ts=to_s(168), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(169), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(170), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(171), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(172), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(173), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(174), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(175), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(176), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(177), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(178), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(179), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(180), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(181), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(182), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(183), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(184), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(185), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(186), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(187), pid=APP_PID, tid=JIT_TID)

trace.add_atrace_begin(
    ts=to_s(188), pid=APP_PID, tid=JIT_TID, buf='JIT compiling something else')
trace.add_atrace_end(ts=to_s(189), pid=APP_PID, tid=JIT_TID)

trace.add_sched(ts=to_s(170), prev_pid=0, next_pid=JIT_TID)
trace.add_sched(ts=to_s(175), prev_pid=JIT_TID, next_pid=0, prev_state='R')
trace.add_sched(ts=to_s(185), prev_pid=0, next_pid=JIT_TID)
trace.add_sched(ts=to_s(190), prev_pid=JIT_TID, next_pid=0)

# JIT slice, but not on JIT thread.
trace.add_atrace_begin(
    ts=to_s(200), pid=APP_PID, tid=SECOND_APP_TID, buf='JIT compiling nothing')
trace.add_atrace_end(ts=to_s(210), pid=APP_PID, tid=SECOND_APP_TID)

# Slice on JIT thread, but name doesn't match
trace.add_atrace_begin(
    ts=to_s(200), pid=APP_PID, tid=JIT_TID, buf='JIT compiled something')
trace.add_atrace_end(ts=to_s(210), pid=APP_PID, tid=JIT_TID)

# GC slices.
trace.add_atrace_begin(
    ts=to_s(300), pid=APP_PID, tid=GC_TID, buf='Background concurrent copying GC')
trace.add_atrace_end(ts=to_s(330), pid=APP_PID, tid=GC_TID)

trace.add_atrace_begin(
    ts=to_s(340), pid=APP_PID, tid=GC_TID, buf='CollectorTransition mark sweep GC')
trace.add_atrace_end(ts=to_s(390), pid=APP_PID, tid=GC_TID)

trace.add_atrace_begin(ts=to_s(320), pid=APP_PID, tid=GC2_TID, buf='semispace GC')
trace.add_atrace_end(ts=to_s(370), pid=APP_PID, tid=GC2_TID)

# Start running copying slice on the first thread
trace.add_sched(ts=to_s(310), prev_pid=0, next_pid=GC_TID)
# Switch to the second thread to run semispace slice
trace.add_sched(ts=to_s(325), prev_pid=GC_TID, next_pid=GC2_TID)
# Switch back to the first thread to run mark sweep slice
trace.add_sched(ts=to_s(350), prev_pid=GC2_TID, next_pid=GC_TID)
# Finish running for GC.
trace.add_sched(ts=to_s(360), prev_pid=GC_TID, next_pid=0)

# Long binder transactions.
trace.add_binder_transaction(1, 10**8, 2 * (10**8), BINDER_TID, APP_PID, 2,
                             10**8 + 1, 2 * (10**8) - 1, SYSTEM_SERVER_TID,
                             SYSTEM_SERVER_PID)

trace.add_binder_transaction(3, 3 * (10**8), 5 * (10**8), FONTS_TID, APP_PID, 4,
                             3 * (10**8) + 1, 5 * (10**8) - 1, BINDER_TID,
                             APP_PID)

# A short binder transaction.
trace.add_binder_transaction(5, 10**7, 5 * (10**7), BINDER_TID, APP_TID, 6,
                             10**7 + 1, 5 * (10**7) - 1, SYSTEM_SERVER_TID,
                             SYSTEM_SERVER_PID)

# Intent successful.
trace.add_atrace_begin(
    ts=to_s(LAUNCH_END_TS + 1),
    pid=SYSTEM_SERVER_PID,
    tid=SYSTEM_SERVER_TID,
    buf='MetricsLogger:launchObserverNotifyActivityLaunchFinished')
trace.add_atrace_end(
    ts=to_s(LAUNCH_END_TS + 2), tid=SYSTEM_SERVER_TID, pid=SYSTEM_SERVER_PID)

sys.stdout.buffer.write(trace.trace.SerializeToString())
