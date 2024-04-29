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

from python.generators.diff_tests.testing import Path, DataPath, Metric
from python.generators.diff_tests.testing import Csv, Json, TextProto, BinaryProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite
from google.protobuf import text_format


class Slices(TestSuite):

  def test_thread_slice(self):
    return DiffTestBlueprint(
        trace=Path('trace.py'),
        query="""
        INCLUDE PERFETTO MODULE slices.with_context;

        SELECT name, ts, dur, depth, thread_name, tid, process_name, pid
        FROM thread_slice;
      """,
        out=Csv("""
        "name","ts","dur","depth","thread_name","tid","process_name","pid"
        "ThreadSlice",5,6,0,"Thread",5,"Process",3
      """))

  def test_process_slice(self):
    return DiffTestBlueprint(
        trace=Path('trace.py'),
        query="""
        INCLUDE PERFETTO MODULE slices.with_context;

        SELECT name, ts, dur, depth, process_name, pid
        FROM process_slice;
      """,
        out=Csv("""
        "name","ts","dur","depth","process_name","pid"
        "ProcessSlice",3,4,0,"Process",3
      """))

  def test_slice_with_process_and_thread_info(self):
    return DiffTestBlueprint(
        trace=Path('trace.py'),
        query="""
        INCLUDE PERFETTO MODULE slices.slices;

        SELECT name, ts, dur, depth, thread_name, tid, process_name, pid
        FROM _slice_with_thread_and_process_info;
      """,
        out=Csv("""
        "name","ts","dur","depth","thread_name","tid","process_name","pid"
        "AsyncSlice",1,2,0,"[NULL]","[NULL]","[NULL]","[NULL]"
        "ProcessSlice",3,4,0,"[NULL]","[NULL]","Process",3
        "ThreadSlice",5,6,0,"Thread",5,"Process",3
      """))

  # Common functions

  def test_slice_flattened(self):
    return DiffTestBlueprint(
        trace=DataPath('chrome_input_with_frame_view.pftrace'),
        query="""
        INCLUDE PERFETTO MODULE slices.flat_slices;

        WITH timestamps AS (
          SELECT 
            ts AS start_ts, 
            ts + dur AS end_ts
          FROM slice 
          WHERE id = 48020
        )
        SELECT e.name, e.ts, e.dur, e.depth
        FROM _slice_flattened e
          JOIN thread_track ON e.track_id = thread_track.id
          JOIN thread USING(utid)
          JOIN timestamps ON e.ts >= timestamps.start_ts 
            AND e.ts + e.dur < timestamps.end_ts 
        WHERE thread.tid;
      """,
        out=Csv("""
        "name","ts","dur","depth"
        "RenderWidgetHostImpl::ForwardGestureEvent",1035869186954176,46000,0
        "LatencyInfo.Flow",1035869187000176,6000,1
        "RenderWidgetHostImpl::ForwardGestureEvent",1035869187006176,14000,0
        "InputRouterImpl::SendGestureEvent",1035869187020176,5000,1
        "FlingController::ObserveAndMaybeConsumeGestureEvent",1035869187025176,4000,2
        "FlingBooster::ObserveGestureEvent",1035869187029176,4000,3
        "FlingController::ObserveAndMaybeConsumeGestureEvent",1035869187033176,2000,2
        "InputRouterImpl::SendGestureEvent",1035869187035176,2000,1
        "TouchActionFilter::FilterGestureEvent",1035869187037176,17000,2
        "InputRouterImpl::SendGestureEvent",1035869187054176,2000,1
        "InputRouterImpl::SendGestureEventWithoutQueueing",1035869187056176,7000,2
        "InputRouterImpl::FilterAndSendWebInputEvent",1035869187063176,4000,3
        "LatencyInfo.Flow",1035869187067176,14000,4
        "TranslateAndScaleWebInputEvent",1035869187081176,5000,5
        "LatencyInfo.Flow",1035869187086176,98000,4
        "InputRouterImpl::FilterAndSendWebInputEvent",1035869187184176,5000,3
        "InputRouterImpl::SendGestureEventWithoutQueueing",1035869187189176,2000,2
        "InputRouterImpl::SendGestureEvent",1035869187191176,2000,1
      """))

  def test_thread_slice_cpu_time(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        INCLUDE PERFETTO MODULE slices.cpu_time;

        SELECT *
        FROM thread_slice_cpu_time
        LIMIT 10;
        """,
        out=Csv("""
        "id","cpu_time"
        0,178646
        1,119740
        2,58073
        3,98698
        4,121979
        5,45000
        6,35104
        7,33333
        8,46926
        9,17865
        """))