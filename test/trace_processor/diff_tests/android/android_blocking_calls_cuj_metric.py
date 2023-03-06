#!/usr/bin/env python3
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

from os import sys, path
import synth_common

# com.android.systemui
SYSUI_PID = 1000
# com.google.android.apps.nexuslauncher
LAUNCHER_PID = 2000

# List of blocking calls
blocking_call_names = [
    'monitor contention with something else', 'SuspendThreadByThreadId 123',
    'LoadApkAssetsFd 123', 'res/heavy_resource.xml', 'binder transaction',
    'inflate', 'Lock contention on thread list lock (owner tid: 1665)'
    'CancellableContinuationImpl#123'
    'relayoutWindow*', 'measure', 'layout', 'configChanged',
    'Contending for pthread mutex', 'Should not be in the metric'
]


def add_main_thread_atrace(trace, ts, ts_end, buf, pid):
  trace.add_atrace_begin(ts=ts, tid=pid, pid=pid, buf=buf)
  trace.add_atrace_end(ts=ts_end, tid=pid, pid=pid)


def add_async_trace(trace, ts, ts_end, buf, pid):
  trace.add_atrace_async_begin(ts=ts, tid=pid, pid=pid, buf=buf)
  trace.add_atrace_async_end(ts=ts_end, tid=pid, pid=pid, buf=buf)


# Adds a set of predefined blocking calls in places near the cuj boundaries to
# verify that only the portion inside the cuj is counted in the metric.
# This happens for all possible blocking call names.
def add_cuj_with_blocking_calls(trace, cuj_name, pid):
  cuj_begin = 2_000_000
  cuj_dur = 15_000_000
  distance_between_cujs_starts = cuj_dur * 2

  for name in blocking_call_names:
    cuj_end = cuj_begin + cuj_dur

    add_async_trace(trace, ts=cuj_begin, ts_end=cuj_end, buf=cuj_name, pid=pid)

    assert cuj_end - cuj_begin >= 10_000_000
    assert cuj_begin >= 2_000_000

    # all outside, before cuj, shouldn't be counted
    add_main_thread_atrace(
        trace,
        ts=cuj_begin - 2_000_000,
        ts_end=cuj_begin - 1_000_000,
        buf=name,
        pid=pid)

    # mid inside, mid outside. Should account for half the time.
    add_main_thread_atrace(
        trace,
        ts=cuj_begin - 1_000_000,
        ts_end=cuj_begin + 1_000_000,
        buf=name,
        pid=pid)

    # completely inside
    add_main_thread_atrace(
        trace,
        ts=cuj_begin + 2_000_000,
        ts_end=cuj_begin + 3_000_000,
        buf=name,
        pid=pid)
    add_main_thread_atrace(
        trace,
        ts=cuj_begin + 4_000_000,
        ts_end=cuj_begin + 7_000_000,
        buf=name,
        pid=pid)

    # mid inside, mid outside
    add_main_thread_atrace(
        trace,
        ts=cuj_end - 1_000_000,
        ts_end=cuj_end + 1_000_000,
        buf=name,
        pid=pid)

    # all outside, after cuj, shouldn't be counted/
    add_main_thread_atrace(
        trace,
        ts=cuj_end + 2_000_000,
        ts_end=cuj_end + 3_000_000,
        buf=name,
        pid=pid)

    cuj_begin += distance_between_cujs_starts

  # Returns a ts that can be used to add more cuj afterwards
  return cuj_begin + cuj_dur + 3_000_000  # + some distance from the next one


# Creates a cuj that contains one of each blocking call.
def add_all_blocking_calls_in_cuj(trace, start_ts, pid):
  blocking_call_dur = 2_000_000
  blocking_call_ts = start_ts

  cuj_dur = len(blocking_call_names) * blocking_call_dur
  add_async_trace(
      trace,
      ts=start_ts,
      ts_end=start_ts + cuj_dur,
      buf="J<CUJ_WITH_MANY_BLOCKING_CALLS>",
      pid=pid)

  for blocking_call in blocking_call_names:
    add_main_thread_atrace(
        trace,
        ts=blocking_call_ts,
        ts_end=blocking_call_ts + blocking_call_dur,
        buf=blocking_call,
        pid=pid)
    blocking_call_ts += blocking_call_dur

  return blocking_call_ts + 1_000_000


# Creates 2 overlapping cuj, and a blocking call that lasts for both of them.
def add_overlapping_cujs_with_blocking_calls(trace, start_ts, pid):
  add_async_trace(
      trace,
      ts=start_ts,
      ts_end=start_ts + 10_000_000,
      buf="J<OVERLAPPING_CUJ_1>",
      pid=pid)
  add_async_trace(
      trace,
      ts=start_ts + 2_000_000,
      ts_end=start_ts + 12_000_000,
      buf="J<OVERLAPPING_CUJ_2>",
      pid=pid)

  add_main_thread_atrace(
      trace,
      ts=start_ts,
      ts_end=start_ts + 12_000_000,
      buf=blocking_call_names[0],
      pid=pid)


def setup_trace():
  trace = synth_common.create_trace()
  trace.add_packet()
  # Creates sysui process and main thread
  trace.add_package_list(
      ts=0, name="com.android.systemui", uid=10001, version_code=1)
  trace.add_process(
      pid=SYSUI_PID, ppid=0, cmdline="com.android.systemui", uid=10001)
  trace.add_thread(
      tid=SYSUI_PID, tgid=SYSUI_PID, cmdline="MainThread", name="MainThread")
  # Creates launcher process and main thread
  trace.add_package_list(
      ts=0,
      name="com.google.android.apps.nexuslauncher",
      uid=10002,
      version_code=1)
  trace.add_process(
      pid=LAUNCHER_PID,
      ppid=1,
      cmdline="com.google.android.apps.nexuslauncher",
      uid=10002)
  trace.add_thread(
      tid=LAUNCHER_PID,
      tgid=LAUNCHER_PID,
      cmdline="MainThread",
      name="MainThread")
  trace.add_ftrace_packet(cpu=0)
  add_async_trace(trace, ts=0, ts_end=5, buf="J<IGNORED>", pid=SYSUI_PID)
  return trace


trace = setup_trace()

# Adding each blocking call in many different CUJ places, in both processes.
add_cuj_with_blocking_calls(trace, "J<TEST_SYSUI_JANK_EVENT>", pid=SYSUI_PID)
# In launcher, let's use a latency event instead. (both should appear)
last_ts = add_cuj_with_blocking_calls(
    trace, "L<TEST_LAUNCHER_LATENCY_EVENT>", pid=LAUNCHER_PID)

last_ts = add_all_blocking_calls_in_cuj(trace, start_ts=last_ts, pid=SYSUI_PID)
add_overlapping_cujs_with_blocking_calls(trace, start_ts=last_ts, pid=SYSUI_PID)

sys.stdout.buffer.write(trace.trace.SerializeToString())
