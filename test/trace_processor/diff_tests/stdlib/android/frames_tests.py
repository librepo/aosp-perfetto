#!/usr/bin/env python3
# Copyright (C) 2024 The Android Open Source Project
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

from python.generators.diff_tests.testing import Path
from python.generators.diff_tests.testing import Csv, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class Frames(TestSuite):

  def test_android_frames_get_frame_table_with_id(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_doframe_depth.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.timeline;
        SELECT frame_id, name, depth
        FROM android_frames_choreographer_do_frame doframe
        JOIN slice USING(id);
        """,
        out=Csv("""
        "frame_id","name","depth"
        10,"Choreographer#doFrame 10",0
        11,"Choreographer#doFrame 11",1
        """))

  def test_android_frames_choreographer_do_frame(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.timeline;

        SELECT * FROM android_frames_choreographer_do_frame;
        """,
        out=Csv("""
        "id","frame_id","ui_thread_utid","upid"
        2,10,2,2
        15,20,2,2
        22,30,2,2
        35,40,2,2
        46,60,2,2
        55,90,2,2
        63,100,2,2
        73,110,2,2
        79,120,2,2
        87,130,2,2
        93,140,2,2
        99,145,2,2
        102,150,2,2
        108,160,2,2
        140,1000,2,2
        """))

  def test_android_frames_draw_frame(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.timeline;

        SELECT * FROM android_frames_draw_frame;
        """,
        out=Csv("""
        "id","frame_id","render_thread_utid","upid"
        8,10,4,2
        16,20,4,2
        23,30,4,2
        41,40,4,2
        50,60,4,2
        57,90,4,2
        60,90,4,2
        66,100,4,2
        69,100,4,2
        74,110,4,2
        80,120,4,2
        89,130,4,2
        95,140,4,2
        100,145,4,2
        105,150,4,2
        109,160,4,2
        146,1000,4,2
        """))

  def test_android_frames(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.timeline;

        SELECT * FROM android_frames;
        """,
        out=Csv("""
        "frame_id","ts","dur","do_frame_id","draw_frame_id","actual_frame_timeline_id","expected_frame_timeline_id","render_thread_utid","ui_thread_utid"
        10,0,16000000,2,8,1,0,4,2
        20,8000000,28000000,15,16,12,11,4,2
        30,30000000,25000000,22,23,21,20,4,2
        40,40000000,40000000,35,41,37,36,4,2
        60,70000000,10000000,46,50,48,47,4,2
        90,100000000,23000000,55,57,54,53,4,2
        90,100000000,23000000,55,60,54,53,4,2
        100,200000000,22000000,63,66,65,64,4,2
        100,200000000,22000000,63,69,65,64,4,2
        110,300000000,61000000,73,74,71,70,4,2
        120,400000000,61000000,79,80,78,77,4,2
        130,500000000,2000000,87,89,85,84,4,2
        140,608600000,17000000,93,95,94,91,4,2
        145,650000000,20000000,99,100,98,97,4,2
        150,700500000,14500000,102,105,104,103,4,2
        160,1070000000,16000000,108,109,132,107,4,2
        1000,1100000000,500000000,140,146,138,137,4,2
        """))

  def test_android_first_frame_after(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.timeline;

        SELECT frame_id FROM android_first_frame_after(100000000);
        """,
        out=Csv("""
        "frame_id"
        100
        """))

  def test_android_frames_overrun(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

        SELECT * FROM android_frames_overrun;
        """,
        out=Csv("""
        "frame_id","overrun"
        10,0
        20,8000000
        30,5000000
        40,20000000
        60,-10000000
        90,3000000
        100,2000000
        110,41000000
        120,41000000
        130,-18000000
        140,5600000
        145,0
        150,-5000000
        160,266000000
        190,0
        200,16000000
        1000,480000000
        """))

  def test_android_app_vsync_delay_per_frame(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

        SELECT * FROM android_app_vsync_delay_per_frame;
        """,
        out=Csv("""
        "frame_id","app_vsync_delay"
        10,0
        20,0
        30,0
        40,0
        60,0
        90,0
        100,0
        110,0
        120,0
        130,0
        140,8600000
        145,0
        150,500000
        160,270000000
        1000,0
        """))

  def test_android_cpu_time_per_frame(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

        SELECT * FROM android_cpu_time_per_frame;
        """,
        out=Csv("""
        "frame_id","app_vsync_delay","do_frame_dur","draw_frame_dur","cpu_time"
        10,0,5000000,1000000,6000000
        20,0,3000000,4000000,7000000
        30,0,3000000,19000000,22000000
        40,0,13000000,7000000,20000000
        60,0,10000000,9000000,19000000
        90,0,15000000,8000000,23000000
        100,0,15000000,8000000,23000000
        110,0,15000000,2000000,17000000
        120,0,15000000,2000000,17000000
        130,0,5000000,4000000,9000000
        140,8600000,1500000,17000000,27100000
        145,0,20000000,3000000,23000000
        150,500000,2000000,13800000,16300000
        160,270000000,2000000,1000000,273000000
        1000,0,100000000,150000000,250000000
        """))

  def test_android_frame_stats(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

        SELECT * FROM android_frame_stats;
        """,
        out=Csv("""
        "frame_id","overrun","cpu_time","ui_time","was_jank","was_slow_frame","was_big_jank","was_huge_jank"
        10,0,6000000,5000000,"[NULL]","[NULL]","[NULL]","[NULL]"
        20,8000000,7000000,3000000,1,"[NULL]","[NULL]","[NULL]"
        30,5000000,22000000,3000000,1,1,"[NULL]","[NULL]"
        40,20000000,20000000,13000000,1,"[NULL]","[NULL]","[NULL]"
        60,-10000000,19000000,10000000,"[NULL]","[NULL]","[NULL]","[NULL]"
        90,3000000,23000000,15000000,1,1,"[NULL]","[NULL]"
        100,2000000,23000000,15000000,1,1,"[NULL]","[NULL]"
        110,41000000,17000000,15000000,1,"[NULL]","[NULL]","[NULL]"
        120,41000000,17000000,15000000,1,"[NULL]","[NULL]","[NULL]"
        130,-18000000,9000000,5000000,"[NULL]","[NULL]","[NULL]","[NULL]"
        140,5600000,27100000,1500000,1,1,"[NULL]","[NULL]"
        145,0,23000000,20000000,"[NULL]",1,"[NULL]","[NULL]"
        150,-5000000,16300000,2000000,"[NULL]","[NULL]","[NULL]","[NULL]"
        160,266000000,273000000,2000000,1,1,1,1
        1000,480000000,250000000,100000000,1,1,1,1
        """))

  def test_android_frame_breakdown(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

        SELECT * FROM _android_frame_breakdown;
        """,
        out=Csv("""
        "frame_id","frame_count","app_vsync_delay","cpu_time","gpu_time","total_time","overtime","upid","act_slice_id","act_track_id"
        10,1,0,5000000,11000000,16000000,0,2,1,5
        20,1,0,18000000,10000000,28000000,8000000,2,12,9
        30,1,0,20000000,5000000,25000000,5000000,2,21,5
        40,1,0,19000000,21000000,40000000,20000000,2,37,9
        60,2,0,17000000,3000000,20000000,0,2,49,5
        90,1,0,14000000,9000000,23000000,3000000,2,54,5
        100,1,0,14000000,8000000,22000000,2000000,2,65,5
        110,3,0,4000000,712000000,716000000,696000000,2,116,5
        120,2,0,4000000,622000000,626000000,606000000,2,121,5
        130,3,0,56000000,492000000,548000000,528000000,2,124,5
        140,2,8600000,17400000,438000000,464000000,444000000,2,129,5
        145,1,0,10000000,10000000,20000000,0,2,98,5
        150,1,500000,14500000,0,15000000,-5000000,2,104,5
        160,1,270000000,-268000000,284000000,286000000,266000000,2,132,26
        1000,1,0,200000000,300000000,500000000,480000000,2,138,5
        """))

  def test_android_frame_jank_breakdown(self):
    return DiffTestBlueprint(
        trace=Path('../../metrics/graphics/android_jank_cuj.py'),
        query="""
        INCLUDE PERFETTO MODULE android.frames.jank_breakdown;

        SELECT * FROM _android_frame_jank_breakdown;
        """,
        out=Csv("""
        "frame_id","frame_count","process_name","upid","track_id","ts","dur","jank_type","jank_total_time","jank_start_latency","jank_cpu_time","jank_gpu_time","jank_overtime","jank_missed_vsync","app_work_duration","major_vsync_dur"
        20,1,"com.android.systemui",2,9,8000000,28000000,"SurfaceFlinger Scheduling, App Deadline Missed",28000000,0,18000000,10000000,8000000,"[NULL]",20000000,"[NULL]"
        30,1,"com.android.systemui",2,5,30000000,25000000,"App Deadline Missed",25000000,0,20000000,5000000,5000000,"[NULL]",20000000,"[NULL]"
        40,1,"com.android.systemui",2,9,40000000,40000000,"App Deadline Missed",40000000,0,19000000,21000000,20000000,"[NULL]",20000000,"[NULL]"
        60,2,"com.android.systemui",2,5,70000000,20000000,"App Deadline Missed",20000000,0,17000000,3000000,0,"[NULL]",20000000,"[NULL]"
        90,1,"com.android.systemui",2,5,100000000,23000000,"App Deadline Missed",23000000,0,14000000,9000000,3000000,"[NULL]",20000000,"[NULL]"
        1000,1,"com.android.systemui",2,5,1100000000,500000000,"App Deadline Missed",500000000,0,200000000,300000000,480000000,"[NULL]",20000000,"[NULL]"
        """))
