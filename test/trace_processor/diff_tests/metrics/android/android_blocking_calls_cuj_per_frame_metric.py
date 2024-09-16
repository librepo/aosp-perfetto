#!/usr/bin/env python3
# Copyright (C) 2024 The Android Open Source Project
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

import synth_common
from os import sys

SYSUI_PID = 5000
SYSUI_UI_TID = 5020
LAUNCHER_PID = 6000
LAUNCHER_UI_TID = 6020

SYSUI_PACKAGE = "com.android.systemui"
LAUNCHER_PACKAGE = "com.google.android.apps.nexuslauncher"

SYSUI_UID = 10001
LAUNCHER_UID = 10002

LAYER_1 = "TX - first_layer#0"
LAYER_2 = "TX - second_layer#1"
LAYER_3 = "TX - third_layer#2"

FIRST_CUJ = "J<BACK_PANEL_ARROW>"
SECOND_CUJ = "J<CUJ_NAME>"


def add_async_trace(trace, ts, ts_end, buf, pid, tid):
  trace.add_atrace_async_begin(ts=ts, tid=tid, pid=pid, buf=buf)
  trace.add_atrace_async_end(ts=ts_end, tid=tid, pid=pid, buf=buf)

def add_ui_thread_atrace(trace, ts, ts_end, buf, tid, pid):
  trace.add_atrace_begin(ts=ts, tid=tid, pid=pid, buf=buf)
  trace.add_atrace_end(ts=ts_end, tid=tid, pid=pid)


def add_instant_event_in_thread(trace, ts, buf, pid, tid):
  trace.add_atrace_instant(ts=ts, tid=tid, pid=pid, buf=buf)


def add_frame(trace, vsync, ts_do_frame, ts_end_do_frame, tid, pid):
  add_ui_thread_atrace(
      trace,
      ts=ts_do_frame,
      ts_end=ts_end_do_frame,
      buf="Choreographer#doFrame %d" % vsync,
      tid=tid,
      pid=pid)

def add_expected_surface_frame_events(ts, dur, token, pid):
  trace.add_expected_surface_frame_start_event(
      ts=ts,
      cookie=100000 + token,
      token=token,
      display_frame_token=100 + token,
      pid=pid,
      layer_name='')
  trace.add_frame_end_event(ts=ts + dur, cookie=100000 + token)

def add_actual_surface_frame_events(ts, dur, token, layer, pid):
  cookie = token + 1
  trace.add_actual_surface_frame_start_event(
      ts=ts,
      cookie=100002 + cookie,
      token=token,
      display_frame_token=token + 100,
      pid=pid,
      present_type=1,
      on_time_finish=1,
      gpu_composition=0,
      jank_type=1,
      prediction_type=3,
      layer_name=layer)
  trace.add_frame_end_event(ts=ts + dur, cookie=100002 + cookie)

def add_blocking_calls_per_frame_multiple_cuj_instance(trace, cuj_name):
  trace.add_atrace_instant_for_track(ts=5_000_001,
                                               buf="FT#beginVsync#20",
                                               pid=SYSUI_PID,
                                               tid=SYSUI_UI_TID,
                                               track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=5_000_010,
                                                   buf="FT#layerId#0",
                                                   pid=SYSUI_PID,
                                                   tid=SYSUI_UI_TID,
                                                   track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=19_000_001,
                                                 buf="FT#endVsync#30",
                                                 pid=SYSUI_PID,
                                                 tid=SYSUI_UI_TID,
                                                 track_name=cuj_name)


  trace.add_atrace_instant_for_track(ts=30_000_001,
                                               buf="FT#beginVsync#60",
                                               pid=SYSUI_PID,
                                               tid=SYSUI_UI_TID,
                                               track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=30_000_010,
                                                   buf="FT#layerId#2",
                                                   pid=SYSUI_PID,
                                                   tid=SYSUI_UI_TID,
                                                   track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=49_000_001,
                                                 buf="FT#endVsync#70",
                                                 pid=SYSUI_PID,
                                                 tid=SYSUI_UI_TID,
                                                 track_name=cuj_name)

  trace.add_atrace_begin(
        ts=13_000_000, buf="binder transaction", tid=SYSUI_UI_TID, pid=SYSUI_PID)
  trace.add_atrace_end(ts=13_500_000, tid=SYSUI_UI_TID, pid=SYSUI_PID)

  trace.add_atrace_begin(
        ts=15_000_000, buf="animation", tid=SYSUI_UI_TID, pid=SYSUI_PID)
  trace.add_atrace_end(ts=17_000_000, tid=SYSUI_UI_TID, pid=SYSUI_PID)

  trace.add_atrace_begin(
        ts=17_000_001, buf="animation", tid=SYSUI_UI_TID, pid=SYSUI_PID)
  trace.add_atrace_end(ts=19_000_000, tid=SYSUI_UI_TID, pid=SYSUI_PID)

  trace.add_atrace_begin(
          ts=33_000_000, buf="binder transaction", tid=SYSUI_UI_TID, pid=SYSUI_PID)
  trace.add_atrace_end(ts=35_500_000, tid=SYSUI_UI_TID, pid=SYSUI_PID)

  # Add Choreographer#doFrame outside CUJ boundary. This frame will not be considered during
  # metric calculation.
  add_frame(
          trace,
          vsync=15,
          ts_do_frame=0,
          ts_end_do_frame=4_000_000,
          tid=SYSUI_UI_TID,
          pid=SYSUI_PID)

  # Add Choreographer#doFrame slices within CUJ boundary.
  add_frame(
        trace,
        vsync=20,
        ts_do_frame=5_000_000,
        ts_end_do_frame=12_000_000,
        tid=SYSUI_UI_TID,
        pid=SYSUI_PID)

  add_frame(
        trace,
        vsync=22,
        ts_do_frame=12_000_001,
        ts_end_do_frame=14_000_001,
        tid=SYSUI_UI_TID,
        pid=SYSUI_PID)

  add_frame(
          trace,
          vsync=24,
          ts_do_frame=14_000_001,
          ts_end_do_frame=20_000_000,
          tid=SYSUI_UI_TID,
          pid=SYSUI_PID)

  add_frame(
          trace,
          vsync=65,
          ts_do_frame=30_000_001,
          ts_end_do_frame=36_000_000,
          tid=SYSUI_UI_TID,
          pid=SYSUI_PID)

  # add a new CUJ in trace.
  add_async_trace(trace, ts=5_000_000, ts_end=20_000_000, buf=cuj_name, pid=SYSUI_PID, tid=SYSUI_UI_TID)
  add_async_trace(trace, ts=30_000_000, ts_end=50_000_000, buf=cuj_name, pid=SYSUI_PID, tid=SYSUI_UI_TID)

  # Add expected and actual frames.
  add_expected_surface_frame_events(ts=0, dur=4_000_000, token=15, pid=SYSUI_PID)
  add_actual_surface_frame_events(ts=0, dur=4_000_000, token=15, layer=LAYER_1, pid=SYSUI_PID)

  add_expected_surface_frame_events(ts=5_000_000, dur=7_000_000, token=20, pid=SYSUI_PID)
  add_actual_surface_frame_events(ts=5_000_001, dur=7_000_000, token=20, layer=LAYER_1, pid=SYSUI_PID)

  add_expected_surface_frame_events(ts=12_000_000, dur=2_000_001, token=22, pid=SYSUI_PID)
  add_actual_surface_frame_events(ts=12_000_001, dur=2_000_001, token=22, layer=LAYER_1, pid=SYSUI_PID)

  add_expected_surface_frame_events(ts=14_000_001, dur=6_000_000, token=24, pid=SYSUI_PID)
  add_actual_surface_frame_events(ts=14_000_002, dur=6_000_000, token=24, layer=LAYER_1, pid=SYSUI_PID)

  add_expected_surface_frame_events(ts=30_000_001, dur=6_000_000, token=65, pid=SYSUI_PID)
  add_actual_surface_frame_events(ts=30_000_002, dur=6_000_000, token=65, layer=LAYER_3, pid=SYSUI_PID)

def add_blocking_call_crossing_frame_boundary(trace, cuj_name):

  add_instant_event_in_thread(
        trace,
        ts=70_000_001,
        buf=cuj_name + "#UIThread",
        pid=LAUNCHER_PID,
        tid=LAUNCHER_UI_TID)

  trace.add_atrace_instant_for_track(ts=70_000_001,
                                                 buf="FT#beginVsync#80",
                                                 pid=LAUNCHER_PID,
                                                 tid=LAUNCHER_UI_TID,
                                                 track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=70_000_010,
                                                 buf="FT#layerId#1",
                                                 pid=LAUNCHER_PID,
                                                 tid=LAUNCHER_UI_TID,
                                                 track_name=cuj_name)

  trace.add_atrace_instant_for_track(ts=89_000_001,
                                                 buf="FT#endVsync#90",
                                                 pid=LAUNCHER_PID,
                                                 tid=LAUNCHER_UI_TID,
                                                 track_name=cuj_name)

  trace.add_atrace_begin(
        ts=83_000_001, buf="animation", tid=LAUNCHER_UI_TID, pid=LAUNCHER_PID)
  trace.add_atrace_end(ts=88_000_000, tid=LAUNCHER_UI_TID, pid=LAUNCHER_PID)

  # Add Choreographer#doFrame outside CUJ boundary. This frame will not be considered during
  # metric calculation.
  add_frame(
          trace,
          vsync=75,
          ts_do_frame=65,
          ts_end_do_frame=69_000_000,
          tid=LAUNCHER_UI_TID,
          pid=LAUNCHER_PID)

  # Add Choreographer#doFrame slices within CUJ boundary.
  add_frame(
          trace,
          vsync=80,
          ts_do_frame=70_000_000,
          ts_end_do_frame=82_000_000,
          tid=LAUNCHER_UI_TID,
          pid=LAUNCHER_PID)

  add_frame(
          trace,
          vsync=82,
          ts_do_frame=86_000_001,
          ts_end_do_frame=90_000_001,
          tid=LAUNCHER_UI_TID,
          pid=LAUNCHER_PID)

  # add a new CUJ in trace.
  add_async_trace(trace, ts=70_000_000, ts_end=90_000_000, buf=cuj_name, pid=LAUNCHER_PID, tid=LAUNCHER_UI_TID)

  # Add expected and actual frames.
  add_expected_surface_frame_events(ts=65_000_000, dur=4_000_000, token=75, pid=LAUNCHER_PID)
  add_actual_surface_frame_events(ts=65_000_000, dur=4_000_000, token=75, layer=LAYER_2, pid=LAUNCHER_PID)

  add_expected_surface_frame_events(ts=70_000_000, dur=16_000_000, token=80, pid=LAUNCHER_PID)
  add_actual_surface_frame_events(ts=70_000_001, dur=16_000_000, token=80, layer=LAYER_2, pid=LAUNCHER_PID)

  add_expected_surface_frame_events(ts=86_000_000, dur=4_000_001, token=82, pid=LAUNCHER_PID)
  add_actual_surface_frame_events(ts=86_000_001, dur=4_000_001, token=82, layer=LAYER_2, pid=LAUNCHER_PID)

def setup_trace():
  trace = synth_common.create_trace()
  trace.add_packet()
  trace.add_package_list(ts=0, name=SYSUI_PACKAGE, uid=SYSUI_UID, version_code=1)
  trace.add_package_list(ts=0, name=LAUNCHER_PACKAGE, uid=LAUNCHER_UID, version_code=2)
  trace.add_process(pid=SYSUI_PID, ppid=1, cmdline=SYSUI_PACKAGE, uid=SYSUI_UID)
  trace.add_process(pid=LAUNCHER_PID, ppid=1, cmdline=LAUNCHER_PACKAGE, uid=LAUNCHER_UID)

  trace.add_thread(
      tid=SYSUI_UI_TID,
      tgid=SYSUI_PID,
      cmdline="BackPanelUiThre",
      name="BackPanelUiThre")

  trace.add_ftrace_packet(cpu=0)
  return trace

trace = setup_trace()
add_blocking_calls_per_frame_multiple_cuj_instance(trace, FIRST_CUJ)
# add_blocking_call_crossing_frame_boundary(trace, SECOND_CUJ)
sys.stdout.buffer.write(trace.trace.SerializeToString())
