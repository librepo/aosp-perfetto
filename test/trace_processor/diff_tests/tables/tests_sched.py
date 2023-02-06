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
from python.generators.diff_tests.testing import Csv, Json, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class TablesSched(TestSuite):
  # Sched table
  def test_synth_1_filter_sched(self):
    return DiffTestBlueprint(
        trace=Path('../common/synth_1.py'),
        query="""
        SELECT ts, cpu, dur FROM sched
        WHERE
          cpu = 1
          AND dur > 50
          AND dur <= 100
          AND ts >= 100
          AND ts <= 400;
        """,
        out=Csv("""
        "ts","cpu","dur"
        170,1,80
        """))

  def test_android_sched_and_ps_b119496959(self):
    return DiffTestBlueprint(
        trace=DataPath('android_sched_and_ps.pb'),
        query="""
        SELECT ts, cpu FROM sched WHERE ts >= 81473797418963 LIMIT 10;
        """,
        out=Csv("""
        "ts","cpu"
        81473797824982,3
        81473797942847,3
        81473798135399,0
        81473798786857,2
        81473798875451,3
        81473799019930,2
        81473799079982,0
        81473800089357,3
        81473800144461,3
        81473800441805,3
        """))

  def test_android_sched_and_ps_b119301023(self):
    return DiffTestBlueprint(
        trace=DataPath('android_sched_and_ps.pb'),
        query="""
        SELECT ts FROM sched
        WHERE ts > 0.1 + 1e9
        LIMIT 10;
        """,
        out=Csv("""
        "ts"
        81473010031230
        81473010109251
        81473010121751
        81473010179772
        81473010203886
        81473010234720
        81473010278522
        81473010308470
        81473010341386
        81473010352792
        """))

  def test_sched_wakeup(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT * FROM spurious_sched_wakeup
        ORDER BY ts LIMIT 10
        """,
        out=Csv("""
        "id","type","ts","thread_state_id","irq_context","utid","waker_utid"
        0,"spurious_sched_wakeup",1735850782904,395,0,230,1465
        1,"spurious_sched_wakeup",1736413914899,852,0,230,1467
        2,"spurious_sched_wakeup",1736977755745,1261,0,230,1469
        3,"spurious_sched_wakeup",1737046900004,1434,0,1472,1473
        4,"spurious_sched_wakeup",1737047159060,1463,0,1474,1472
        5,"spurious_sched_wakeup",1737081636170,2721,0,1214,1319
        6,"spurious_sched_wakeup",1737108696536,4684,0,501,557
        7,"spurious_sched_wakeup",1737153309978,6080,0,11,506
        8,"spurious_sched_wakeup",1737165240546,6562,0,565,499
        9,"spurious_sched_wakeup",1737211563344,8645,0,178,1195
        """))

  def test_raw_common_flags(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT * FROM raw WHERE common_flags != 0 ORDER BY ts LIMIT 10
        """,
        out=Csv("""
        "id","type","ts","name","cpu","utid","arg_set_id","common_flags"
        3,"ftrace_event",1735489788930,"sched_waking",0,300,4,1
        4,"ftrace_event",1735489812571,"sched_waking",0,300,5,1
        5,"ftrace_event",1735489833977,"sched_waking",1,305,6,1
        8,"ftrace_event",1735489876788,"sched_waking",1,297,9,1
        9,"ftrace_event",1735489879097,"sched_waking",0,304,10,1
        12,"ftrace_event",1735489933912,"sched_waking",0,428,13,1
        14,"ftrace_event",1735489972385,"sched_waking",1,232,15,1
        17,"ftrace_event",1735489999987,"sched_waking",1,232,15,1
        19,"ftrace_event",1735490039439,"sched_waking",1,298,18,1
        20,"ftrace_event",1735490042084,"sched_waking",1,298,19,1
        """))

  def test_thread_executing_span_graph(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          ts,
          dur,
          tid,
          pid,
          thread_name,
          process_name,
          waker_thread_name,
          waker_process_name,
          blocked_dur,
          blocked_state,
          blocked_function
        FROM experimental_thread_executing_span_graph
          WHERE blocked_function IS NOT NULL
        ORDER BY ts, tid
        LIMIT 10
        """,
        out=Csv("""
        "ts","dur","tid","pid","thread_name","process_name","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function"
        1736413946850,576475,527,527,"adbd","/apex/com.android.adbd/bin/adbd","shell svc 3476","/apex/com.android.adbd/bin/adbd",507,"D","__down_read_common"
        1737047193524,1070032,3482,3482,"cmd","cmd","binder:3482_2","cmd",3892,"D","rwsem_down_write_slowpath"
        1737107227334,13924,15,15,"rcub/0","rcub/0","ActivityManager","system_server",10790,"D","rcu_boost_kthread"
        1737107244629,14884,17,17,"rcu_exp_gp_kthr","rcu_exp_gp_kthr","system_server","system_server",41867,"D","rcu_exp_sel_wait_wake"
        1737107251086,7335,15,15,"rcub/0","rcub/0","system_server","system_server",9828,"D","rcu_boost_kthread"
        1737107254718,"[NULL]",1821,1800,"binder:1800_1","com.android.music","rcu_exp_gp_kthr","rcu_exp_gp_kthr",75180,"D","synchronize_rcu_expedited"
        1737114706120,6053987,1801,1789,"binder:1789_1","com.android.provision","Jit thread pool","com.android.providers.media.module",5495734,"D","rwsem_down_write_slowpath"
        1737116846911,"[NULL]",2125,2110,"Profile Saver","com.android.externalstorage","binder:1789_1","com.android.provision",2664091,"D","rwsem_down_write_slowpath"
        1737120785844,15257,15,15,"rcub/0","rcub/0","ActivityManager","system_server",9143,"D","rcu_boost_kthread"
        1737120805447,16572,17,17,"rcu_exp_gp_kthr","rcu_exp_gp_kthr","android.bg","system_server",47725,"D","rcu_exp_sel_wait_wake"
        """))

  def test_thread_executing_span_graph_contains_forked_states(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          ts,
          dur,
          tid,
          pid,
          thread_name,
          process_name,
          waker_thread_name,
          waker_process_name,
          blocked_dur,
          blocked_state,
          blocked_function
        FROM experimental_thread_executing_span_graph
          WHERE id = 348
        """,
        out=Csv("""
        "ts","dur","tid","pid","thread_name","process_name","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function"
        1735842081507,293868,3475,527,"shell svc 3474","/apex/com.android.adbd/bin/adbd","adbd","/apex/com.android.adbd/bin/adbd","[NULL]","[NULL]","[NULL]"
        """))

  def test_thread_executing_span_graph_accepts_null_irq_context(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_switch_original.pb'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT COUNT(*) AS count FROM experimental_thread_executing_span_graph
        """,
        out=Csv("""
        "count"
        7
        """))

  def test_thread_executing_span_descendants_null(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          ts,
          dur,
          tid,
          pid,
          thread_name,
          process_name,
          waker_thread_name,
          waker_process_name,
          blocked_dur,
          blocked_state,
          blocked_function,
          depth,
          is_root
        FROM EXPERIMENTAL_THREAD_EXECUTING_SPAN_DESCENDANTS(NULL)
        ORDER BY depth DESC, ts, tid
        LIMIT 10
        """,
        out=Csv("""
        "ts","dur","tid","pid","thread_name","process_name","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function","depth","is_root"
        1737289447931,"[NULL]",447,447,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example","android.bg","system_server",11816,"S","[NULL]",147,0
        1737289429071,22394,670,642,"android.bg","system_server","android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8582,"S","[NULL]",146,0
        1737289416526,19589,447,447,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example","android.bg","system_server",12072,"S","[NULL]",145,0
        1737289397259,23230,670,642,"android.bg","system_server","android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8709,"S","[NULL]",144,0
        1737289384895,19559,447,447,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example","android.bg","system_server",12367,"S","[NULL]",143,0
        1737289363854,24696,670,642,"android.bg","system_server","android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",15517,"S","[NULL]",142,0
        1737289343262,29266,447,447,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example","android.bg","system_server",8978146,"S","[NULL]",141,0
        1737280327177,11193,404,398,"binder:398_2","/apex/com.android.os.statsd/bin/statsd","statsd.writer","/apex/com.android.os.statsd/bin/statsd",4756885,"S","[NULL]",140,0
        1737280356187,8992150,670,642,"android.bg","system_server","android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",15407,"S","[NULL]",140,0
        1737280299351,34047,633,398,"statsd.writer","/apex/com.android.os.statsd/bin/statsd","android.bg","system_server",4732235,"S","[NULL]",139,0
        """))

  def test_thread_executing_span_ancestors_null(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          ts,
          dur,
          tid,
          pid,
          thread_name,
          process_name,
          waker_thread_name,
          waker_process_name,
          blocked_dur,
          blocked_state,
          blocked_function,
          height,
          is_leaf
        FROM EXPERIMENTAL_THREAD_EXECUTING_SPAN_ANCESTORS(NULL)
        ORDER BY height DESC, ts, tid
        LIMIT 10
        """,
        out=Csv("""
        "ts","dur","tid","pid","thread_name","process_name","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function","height","is_leaf"
        1737491479064,104011,3508,3487,"CodecLooper","com.android.providers.media.module","HwBinder:563_5","media.swcodec",156903,"S","[NULL]",79,0
        1737491479064,104011,3508,3487,"CodecLooper","com.android.providers.media.module","HwBinder:563_5","media.swcodec",156903,"S","[NULL]",79,0
        1737491571706,57147,1290,563,"HwBinder:563_5","media.swcodec","CodecLooper","com.android.providers.media.module",70723,"S","[NULL]",78,0
        1737491571706,57147,1290,563,"HwBinder:563_5","media.swcodec","CodecLooper","com.android.providers.media.module",70723,"S","[NULL]",78,0
        1737491617751,74389,3508,3487,"CodecLooper","com.android.providers.media.module","HwBinder:563_5","media.swcodec",34676,"S","[NULL]",77,0
        1737491617751,74389,3508,3487,"CodecLooper","com.android.providers.media.module","HwBinder:563_5","media.swcodec",34676,"S","[NULL]",77,0
        1740045485197,2703108,3549,3549,"externalstorage","com.android.externalstorage","binder:3549_2","com.android.externalstorage",12018388,"S","[NULL]",77,0
        1740101804864,128115892,3548,3487,"AsyncTask #1","com.android.providers.media.module","binder:553_3","/system/bin/mediaserver",17486,"S","[NULL]",77,0
        1737491682185,36565,1290,563,"HwBinder:563_5","media.swcodec","CodecLooper","com.android.providers.media.module",53332,"S","[NULL]",76,0
        1737491682185,36565,1290,563,"HwBinder:563_5","media.swcodec","CodecLooper","com.android.providers.media.module",53332,"S","[NULL]",76,0
        """))

  def test_thread_executing_span_descendants_id(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          thread_name,
          waker_thread_name,
          depth,
          is_root
        FROM EXPERIMENTAL_THREAD_EXECUTING_SPAN_DESCENDANTS(10834) ORDER BY depth
        """,
        out=Csv("""
        "thread_name","waker_thread_name","depth","is_root"
        "android.hardwar","android.bg",0,0
        "android.bg","android.hardwar",1,0
        "android.hardwar","android.bg",2,0
        """))

  def test_thread_executing_span_ancestors_id(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT
          thread_name,
          waker_thread_name,
          height,
          is_leaf
        FROM EXPERIMENTAL_THREAD_EXECUTING_SPAN_ANCESTORS(10840) ORDER BY height
        """,
        out=Csv("""
        "thread_name","waker_thread_name","height","is_leaf"
        "android.hardwar","android.bg",0,1
        "android.bg","android.hardwar",1,0
        """))

  def test_thread_executing_span_from_non_sleep_thread_state(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT EXPERIMENTAL_THREAD_EXECUTING_SPAN_ID_FROM_THREAD_STATE_ID(11933) AS thread_executing_span_id
        """,
        out=Csv("""
        "thread_executing_span_id"
        11888
        """))

  def test_thread_executing_span_from_sleep_thread_state(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.thread_executing_span');
        SELECT EXPERIMENTAL_THREAD_EXECUTING_SPAN_ID_FROM_THREAD_STATE_ID(11845) AS thread_executing_span_id
        """,
        out=Csv("""
        "thread_executing_span_id"
        "[NULL]"
        """))
