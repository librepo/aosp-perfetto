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

from python.generators.diff_tests.testing import Path, DataPath, Metric
from python.generators.diff_tests.testing import Csv, Json, Systrace
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class WattsonStdlib(TestSuite):
  def test_wattson_system_state(self):
    perfetto_trace = (
    """    <idle>-0     (-----) [002] .... 360.162500: cpu_idle: state=1 cpu_id=0
    <idle>-0     (-----) [004] .... 360.162501: cpu_idle: state=1 cpu_id=1
    <idle>-0     (-----) [000] .... 360.162502: cpu_idle: state=1 cpu_id=2
    <idle>-0     (-----) [001] .... 360.162503: cpu_idle: state=1 cpu_id=3
    <idle>-0     (-----) [007] .... 360.162504: cpu_idle: state=1 cpu_id=4
    <idle>-0     (-----) [007] .... 360.162505: cpu_idle: state=1 cpu_id=5
    <idle>-0     (-----) [007] .... 360.162506: cpu_idle: state=1 cpu_id=6
    <idle>-0     (-----) [007] .... 360.162507: cpu_idle: state=1 cpu_id=7
   sugov:0-481   (  481) [001] .... 360.162508: cpu_frequency: state=300000 cpu_id=0
   sugov:0-481   (  481) [001] .... 360.162509: cpu_frequency: state=300000 cpu_id=1
   sugov:0-481   (  481) [001] .... 360.162510: cpu_frequency: state=300000 cpu_id=2
   sugov:0-481   (  481) [001] .... 360.162511: cpu_frequency: state=300000 cpu_id=3
   sugov:0-481   (  481) [001] .... 360.162515: cpu_frequency: state=400000 cpu_id=4
   sugov:0-481   (  481) [001] .... 360.162516: cpu_frequency: state=400000 cpu_id=5
   sugov:0-481   (  481) [001] .... 360.162517: cpu_frequency: state=500000 cpu_id=6
   sugov:0-481   (  481) [001] .... 360.162518: cpu_frequency: state=500000 cpu_id=7
simpleperf-4178  ( 4178) [004] .... 360.162519: tracing_mark_write: C|4178|arm_dsu_0/l3d_cache/_cpu0|1388370
simpleperf-4178  ( 4178) [004] .... 360.162522: tracing_mark_write: C|4178|arm_dsu_0/bus_access/_cpu0|767329
    <idle>-0     (-----) [001] .... 360.162553: cpu_idle: state=4294967295 cpu_id=1
    <idle>-0     (-----) [002] .... 360.162553: cpu_idle: state=0 cpu_id=2
    <idle>-0     (-----) [004] .... 360.162593: cpu_idle: state=0 cpu_id=4
    <idle>-0     (-----) [000] .... 360.162594: cpu_idle: state=0 cpu_id=0
    <idle>-0     (-----) [001] .... 360.162621: cpu_idle: state=0 cpu_id=1
    <idle>-0     (-----) [007] .... 360.162622: cpu_idle: state=0 cpu_id=7
    <idle>-0     (-----) [007] .... 360.162623: cpu_idle: state=4294967295 cpu_id=5
    <idle>-0     (-----) [004] .... 360.163977: cpu_idle: state=4294967295 cpu_id=4
    <idle>-0     (-----) [000] .... 360.163988: cpu_idle: state=0 cpu_id=0
    <idle>-0     (-----) [001] .... 360.164002: cpu_idle: state=4294967295 cpu_id=1
    <idle>-0     (-----) [007] .... 360.164002: cpu_idle: state=4294967295 cpu_id=7
    <idle>-0     (-----) [002] .... 360.164002: cpu_idle: state=4294967295 cpu_id=2
    <idle>-0     (-----) [006] .... 360.164003: cpu_idle: state=4294967295 cpu_id=6
    <idle>-0     (-----) [003] .... 360.164003: cpu_idle: state=4294967295 cpu_id=3
    <idle>-0     (-----) [000] .... 360.164003: cpu_idle: state=4294967295 cpu_id=0
    <idle>-0     (-----) [007] .... 360.164031: cpu_idle: state=0 cpu_id=7
    <idle>-0     (-----) [002] .... 360.164051: cpu_idle: state=0 cpu_id=2
    <idle>-0     (-----) [001] .... 360.164052: cpu_idle: state=0 cpu_id=1
    <idle>-0     (-----) [000] .... 360.164055: cpu_idle: state=0 cpu_id=0
   sugov:4-482   (  482) [004] .... 360.164062: cpu_frequency: state=1328000 cpu_id=4
   sugov:4-482   (  482) [004] .... 360.164063: cpu_frequency: state=1328000 cpu_id=5
    <idle>-0     (-----) [006] .... 360.164087: cpu_idle: state=0 cpu_id=6
    <idle>-0     (-----) [004] .... 360.164103: cpu_idle: state=0 cpu_id=4
    <idle>-0     (-----) [003] .... 360.164153: cpu_idle: state=0 cpu_id=3
    <idle>-0     (-----) [004] .... 360.167022: cpu_idle: state=4294967295 cpu_id=4
    <idle>-0     (-----) [003] .... 360.167097: cpu_idle: state=4294967295 cpu_id=3
    <idle>-0     (-----) [002] .... 360.167110: cpu_idle: state=4294967295 cpu_id=2
    <idle>-0     (-----) [001] .... 360.167116: cpu_idle: state=4294967295 cpu_id=1
    <idle>-0     (-----) [004] .... 360.167149: cpu_idle: state=0 cpu_id=4
   sugov:0-481   (  481) [001] .... 360.167151: cpu_frequency: state=1598000 cpu_id=0
   sugov:0-481   (  481) [001] .... 360.167153: cpu_frequency: state=1598000 cpu_id=1
   sugov:0-481   (  481) [001] .... 360.167154: cpu_frequency: state=1598000 cpu_id=2
   sugov:0-481   (  481) [001] .... 360.167156: cpu_frequency: state=1598000 cpu_id=3
    <idle>-0     (-----) [001] .... 360.167184: cpu_idle: state=0 cpu_id=1
    <idle>-0     (-----) [000] .... 360.167256: cpu_idle: state=4294967295 cpu_id=0
    <idle>-0     (-----) [007] .... 360.167318: cpu_idle: state=4294967295 cpu_id=7
    <idle>-0     (-----) [001] .... 360.167318: cpu_idle: state=4294967295 cpu_id=1
    <idle>-0     (-----) [002] .... 360.167371: cpu_idle: state=0 cpu_id=2
    <idle>-0     (-----) [007] .... 360.167405: cpu_idle: state=0 cpu_id=7
    <idle>-0     (-----) [004] .... 360.167842: cpu_idle: state=0 cpu_id=4
    <idle>-0     (-----) [007] .... 360.167856: cpu_idle: state=0 cpu_id=5
    <idle>-0     (-----) [000] .... 360.167887: cpu_idle: state=0 cpu_id=0
    <idle>-0     (-----) [002] .... 360.168002: cpu_idle: state=4294967295 cpu_id=2
    <idle>-0     (-----) [004] .... 360.168002: cpu_idle: state=4294967295 cpu_id=4
    <idle>-0     (-----) [000] .... 360.168002: cpu_idle: state=4294967295 cpu_id=0
    <idle>-0     (-----) [001] .... 360.168002: cpu_idle: state=4294967295 cpu_id=1
    <idle>-0     (-----) [007] .... 360.168002: cpu_idle: state=4294967295 cpu_id=7
    <idle>-0     (-----) [007] .... 360.168026: cpu_idle: state=0 cpu_id=7
   sugov:4-482   (  482) [004] .... 360.168051: cpu_frequency: state=1491000 cpu_id=4
   sugov:4-482   (  482) [004] .... 360.168051: cpu_frequency: state=1491000 cpu_id=5
   sugov:0-481   (  481) [001] .... 360.169004: cpu_frequency: state=1803000 cpu_id=0
   sugov:0-481   (  481) [001] .... 360.169006: cpu_frequency: state=1803000 cpu_id=1
   sugov:0-481   (  481) [001] .... 360.169007: cpu_frequency: state=1803000 cpu_id=2
   sugov:0-481   (  481) [001] .... 360.169008: cpu_frequency: state=1803000 cpu_id=3
    <idle>-0     (-----) [006] .... 360.169083: cpu_idle: state=0 cpu_id=6
    <idle>-0     (-----) [006] .... 360.169157: cpu_idle: state=4294967295 cpu_id=6
    <idle>-0     (-----) [004] .... 360.169200: cpu_idle: state=4294967295 cpu_id=4
    <idle>-0     (-----) [002] .... 360.169367: cpu_idle: state=4294967295 cpu_id=2
    <idle>-0     (-----) [004] .... 360.169380: cpu_idle: state=0 cpu_id=4
   sugov:6-483   (  483) [007] .... 360.169387: cpu_frequency: state=851000 cpu_id=6
   sugov:6-483   (  483) [007] .... 360.169388: cpu_frequency: state=851000 cpu_id=7
simpleperf-4178  ( 4178) [002] .... 360.171757: tracing_mark_write: C|4178|arm_dsu_0/l3d_cache/_cpu0|1036561
    <idle>-0     (-----) [000] .... 360.171772: cpu_idle: state=4294967295 cpu_id=0
    <idle>-0     (-----) [000] .... 360.171777: cpu_idle: state=0 cpu_id=0
simpleperf-4178  ( 4178) [002] .... 360.171780: tracing_mark_write: C|4178|arm_dsu_0/bus_access/_cpu0|1070220
    <idle>-0     (-----) [002] .... 360.171781: cpu_idle: state=1 cpu_id=0
    <idle>-0     (-----) [004] .... 360.171782: cpu_idle: state=1 cpu_id=1
    <idle>-0     (-----) [000] .... 360.171783: cpu_idle: state=0 cpu_id=2
    <idle>-0     (-----) [001] .... 360.171784: cpu_idle: state=0 cpu_id=3
    <idle>-0     (-----) [007] .... 360.171785: cpu_idle: state=1 cpu_id=4
    <idle>-0     (-----) [007] .... 360.171786: cpu_idle: state=1 cpu_id=5
    <idle>-0     (-----) [007] .... 360.171787: cpu_idle: state=1 cpu_id=6
    <idle>-0     (-----) [007] .... 360.171788: cpu_idle: state=0 cpu_id=7
   sugov:0-481   (  481) [001] .... 360.171789: cpu_frequency: state=300000 cpu_id=0
   sugov:0-481   (  481) [001] .... 360.171790: cpu_frequency: state=300000 cpu_id=1
   sugov:0-481   (  481) [001] .... 360.171791: cpu_frequency: state=300000 cpu_id=2
   sugov:0-481   (  481) [001] .... 360.171792: cpu_frequency: state=300000 cpu_id=3
   sugov:0-481   (  481) [001] .... 360.171793: cpu_frequency: state=400000 cpu_id=4
   sugov:0-481   (  481) [001] .... 360.171794: cpu_frequency: state=400000 cpu_id=5
   sugov:0-481   (  481) [001] .... 360.171795: cpu_frequency: state=500000 cpu_id=6
   sugov:0-481   (  481) [001] .... 360.171796: cpu_frequency: state=500000 cpu_id=7
   """)

    expected = ("""
        "duration","l3_count","ddr_count","freq_0","idle_0","freq_1","idle_1","freq_2","idle_2","freq_3","idle_3","freq_4","idle_4","freq_5","idle_5","freq_6","idle_6","freq_7","idle_7","suspended"
        2869000,431179,237791,300000,0,300000,0,300000,0,300000,0,1328000,0,1328000,-1,500000,0,500000,0,0
        2389000,356035,198006,1803000,-1,1803000,"[NULL]",1803000,"[NULL]",1803000,"[NULL]",1491000,"[NULL]",1491000,"[NULL]",851000,"[NULL]",851000,"[NULL]",0
        1354000,203491,112223,300000,0,300000,0,300000,0,300000,1,400000,0,400000,-1,500000,1,500000,0,0
        953000,143225,78987,1598000,-1,1598000,"[NULL]",1598000,-1,1598000,"[NULL]",1491000,-1,1491000,"[NULL]",500000,0,500000,"[NULL]",0
        451000,67780,37380,1598000,-1,1598000,-1,1598000,0,1598000,"[NULL]",1328000,0,1328000,-1,500000,0,500000,0,0
        210000,31560,17405,1803000,-1,1803000,"[NULL]",1803000,-1,1803000,"[NULL]",1491000,-1,1491000,"[NULL]",500000,"[NULL]",500000,"[NULL]",0
        149000,22393,12349,1803000,-1,1803000,"[NULL]",1803000,-1,1803000,"[NULL]",1491000,-1,1491000,"[NULL]",500000,0,500000,"[NULL]",0
        115000,17283,9532,1598000,0,1598000,-1,1598000,0,1598000,"[NULL]",1328000,0,1328000,"[NULL]",500000,0,500000,0,0
        75000,11272,6216,300000,0,300000,0,300000,0,300000,0,1328000,-1,1328000,-1,500000,0,500000,0,0
        72000,10821,5968,1598000,0,1598000,0,1598000,-1,1598000,"[NULL]",1328000,0,1328000,-1,500000,0,500000,0,0
        """
    )

    test = DiffTestBlueprint(
        trace = Systrace(perfetto_trace),
        query = (
            """
            INCLUDE PERFETTO MODULE wattson.system_state;
            SELECT * FROM wattson_system_states LIMIT 10;
             """
        ),
        out = Csv(expected)
    )
    return test

