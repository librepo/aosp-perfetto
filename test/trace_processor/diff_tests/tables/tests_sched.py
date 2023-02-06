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

  def test_sched_wakeup_graph(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.sched_wakeup');
        SELECT * FROM experimental_sched_wakeup_graph WHERE blocked_function IS NOT NULL ORDER BY ts LIMIT 10
        """,
        out=Csv("""
        "parent_id","id","ts","dur","tid","pid","utid","upid","thread_name","process_name","waker_tid","waker_pid","waker_utid","waker_upid","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function"
        "[NULL]",868,1736413946850,576475,527,527,230,230,"adbd","/apex/com.android.adbd/bin/adbd",3477,527,1467,230,"shell svc 3476","/apex/com.android.adbd/bin/adbd",507,"D","__down_read_common"
        "[NULL]",1468,1737047193524,1070032,3482,3482,1472,302,"cmd","cmd",3484,3482,1474,302,"binder:3482_2","cmd",3892,"D","rwsem_down_write_slowpath"
        4239,4633,1737107227334,13924,15,15,12,12,"rcub/0","rcub/0",671,642,507,250,"ActivityManager","system_server",10790,"D","rcu_boost_kthread"
        4604,4640,1737107244629,14884,17,17,14,14,"rcu_exp_gp_kthr","rcu_exp_gp_kthr",642,642,250,250,"system_server","system_server",41867,"D","rcu_exp_sel_wait_wake"
        4604,4641,1737107251086,7335,15,15,12,12,"rcub/0","rcub/0",642,642,250,250,"system_server","system_server",9828,"D","rcu_boost_kthread"
        4640,4644,1737107254718,"[NULL]",1821,1800,1071,265,"binder:1800_1","com.android.music",17,17,14,14,"rcu_exp_gp_kthr","rcu_exp_gp_kthr",75180,"D","synchronize_rcu_expedited"
        "[NULL]",4846,1737114706120,6053987,1801,1789,1057,264,"binder:1789_1","com.android.provision",1770,1763,1005,262,"Jit thread pool","com.android.providers.media.module",5495734,"D","rwsem_down_write_slowpath"
        4846,4852,1737116846911,"[NULL]",2125,2110,1213,275,"Profile Saver","com.android.externalstorage",1801,1789,1057,264,"binder:1789_1","com.android.provision",2664091,"D","rwsem_down_write_slowpath"
        2190,4906,1737120785844,15257,15,15,12,12,"rcub/0","rcub/0",674,642,510,250,"ActivityManager","system_server",9143,"D","rcu_boost_kthread"
        2613,4915,1737120805447,16572,17,17,14,14,"rcu_exp_gp_kthr","rcu_exp_gp_kthr",670,642,506,250,"android.bg","system_server",47725,"D","rcu_exp_sel_wait_wake"
        """))

  def test_sched_wakeup_descendants_null(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.sched_wakeup');
        SELECT * FROM EXPERIMENTAL_SCHED_WAKEUP_DESCENDANTS(NULL) ORDER BY ts,utid LIMIT 10
        """,
        out=Csv("""
        "parent_id","id","ts","dur","tid","pid","utid","upid","thread_name","process_name","waker_tid","waker_pid","waker_utid","waker_upid","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function","depth","root_id"
        "[NULL]",53,1735493519414,105467,575,224,304,89,"logd.reader.per","/system/bin/logd",237,224,302,89,"logd.klogd","/system/bin/logd",3622905,"S","[NULL]",0,53
        53,56,1735493600166,331632,562,562,243,243,"logcat","/system/bin/logcat",575,224,304,89,"logd.reader.per","/system/bin/logd",3382889,"S","[NULL]",1,53
        "[NULL]",120,1735589969029,59420,713,642,532,250,"SensorService","system_server",463,451,364,212,"android.hardwar","/vendor/bin/hw/android.hardware.sensors-service.example",66750980,"S","[NULL]",0,120
        120,123,1735590010902,302285,661,642,499,250,"android.ui","system_server",713,642,532,250,"SensorService","system_server",66502051,"S","[NULL]",1,120
        120,125,1735590019627,201617,642,642,250,250,"system_server","system_server",713,642,532,250,"SensorService","system_server",66613715,"S","[NULL]",1,120
        "[NULL]",158,1735636383107,347668,158,1,298,1,"init","/system/bin/init",530,530,232,232,"traced_probes","/system/bin/traced_probes",146327141,"S","[NULL]",0,158
        158,164,1735636583112,25908,530,530,232,232,"traced_probes","/system/bin/traced_probes",158,1,298,1,"init","/system/bin/init",182330,"S","[NULL]",1,158
        158,167,1735636653979,32198,541,527,420,230,"adbd","/apex/com.android.adbd/bin/adbd",158,1,298,1,"init","/system/bin/init",146585766,"S","[NULL]",1,158
        158,168,1735636661836,104141,544,527,421,230,"adbd","/apex/com.android.adbd/bin/adbd",158,1,298,1,"init","/system/bin/init",146051598,"S","[NULL]",1,158
        158,170,1735636679264,1002847,1,1,1,1,"init","/system/bin/init",158,1,298,1,"init","/system/bin/init",145260474,"S","[NULL]",1,158
        """))

  def test_sched_wakeup_descendants_id(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.sched_wakeup');
        SELECT * FROM EXPERIMENTAL_SCHED_WAKEUP_DESCENDANTS(10760) ORDER BY ts
        """,
        out=Csv("""
        "parent_id","id","ts","dur","tid","pid","utid","upid","thread_name","process_name","waker_tid","waker_pid","waker_utid","waker_upid","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function","depth","root_id"
        10757,10760,1737275665530,22721,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8496,"S","[NULL]",0,10760
        10760,10763,1737275684380,19284,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",11823,"S","[NULL]",1,10760
        10763,10766,1737275696637,22380,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8386,"S","[NULL]",2,10760
        10766,10769,1737275715479,19015,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",11815,"S","[NULL]",3,10760
        10769,10772,1737275727604,4613176,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8587,"S","[NULL]",4,10760
        10772,10780,1737280299351,34047,633,398,324,176,"statsd.writer","/apex/com.android.os.statsd/bin/statsd",670,642,506,250,"android.bg","system_server",4732235,"S","[NULL]",5,10760
        10780,10783,1737280327177,11193,404,398,323,176,"binder:398_2","/apex/com.android.os.statsd/bin/statsd",633,398,324,176,"statsd.writer","/apex/com.android.os.statsd/bin/statsd",4756885,"S","[NULL]",6,10760
        10772,10786,1737280334965,30151,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",4600471,"S","[NULL]",5,10760
        10786,10791,1737280356187,8992150,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",15407,"S","[NULL]",6,10760
        10791,10822,1737289343262,29266,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",8978146,"S","[NULL]",7,10760
        10822,10825,1737289363854,24696,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",15517,"S","[NULL]",8,10760
        10825,10828,1737289384895,19559,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",12367,"S","[NULL]",9,10760
        10828,10831,1737289397259,23230,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8709,"S","[NULL]",10,10760
        10831,10834,1737289416526,19589,447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",12072,"S","[NULL]",11,10760
        10834,10837,1737289429071,22394,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8582,"S","[NULL]",12,10760
        10837,10840,1737289447931,"[NULL]",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",11816,"S","[NULL]",13,10760
        """))


  def test_sched_wakeup_ancestors(self):
    return DiffTestBlueprint(
        trace=DataPath('sched_wakeup_trace.atr'),
        query="""
        SELECT IMPORT('experimental.sched_wakeup');
        SELECT * FROM EXPERIMENTAL_SCHED_WAKEUP_ANCESTORS(10840) ORDER BY ts LIMIT 10
        """,
        out=Csv("""
        "parent_id","id","ts","dur","tid","pid","utid","upid","thread_name","process_name","waker_tid","waker_pid","waker_utid","waker_upid","waker_thread_name","waker_process_name","blocked_dur","blocked_state","blocked_function","height"
        10834,10837,1737289429071,22394,670,642,506,250,"android.bg","system_server",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",8582,"S","[NULL]",1
        10837,10840,1737289447931,"[NULL]",447,447,208,208,"android.hardwar","/vendor/bin/hw/android.hardware.memtrack-service.example",670,642,506,250,"android.bg","system_server",11816,"S","[NULL]",0
        """))
