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

from python.generators.diff_tests.testing import Csv, Path, DataPath
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class WattsonStdlib(TestSuite):

  # Test on Raven for checking system states and the DSU PMU counts.
  def test_wattson_dsu_pmu(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_dsu_pmu.pb'),
        query="""
        INCLUDE PERFETTO MODULE wattson.system_state;
        SELECT * FROM wattson_system_states
        LIMIT 20;
        """,
        out=Csv("""
            "duration","l3_count","ddr_count","freq_0","idle_0","freq_1","idle_1","freq_2","idle_2","freq_3","idle_3","freq_4","idle_4","freq_5","idle_5","freq_6","idle_6","freq_7","idle_7","suspended"
            648170050,1322677,420913,300000,1,300000,1,300000,1,300000,1,400000,1,400000,1,500000,1,500000,1,0
            579533691,"[NULL]","[NULL]",300000,1,300000,1,300000,1,300000,1,"[NULL]",1,"[NULL]",1,500000,1,500000,1,0
            134000401,120324,43141,300000,-1,300000,1,300000,1,300000,1,400000,1,400000,1,500000,1,500000,1,0
            122234370,5895300,2364548,574000,0,574000,1,574000,0,574000,0,553000,0,553000,0,500000,1,500000,1,0
            59469691,2809956,1238846,574000,0,574000,1,574000,1,574000,0,553000,0,553000,0,500000,1,500000,0,0
            58523231,"[NULL]","[NULL]",300000,1,300000,1,300000,1,300000,1,"[NULL]","[NULL]","[NULL]","[NULL]",500000,1,500000,1,0
            55983684,274653,309167,300000,1,300000,1,300000,1,300000,1,400000,1,400000,1,500000,-1,500000,1,0
            53081828,72449,26527,300000,1,300000,-1,300000,1,300000,1,400000,1,400000,1,500000,1,500000,1,0
            50664181,2364802,1133322,574000,0,574000,1,574000,1,574000,0,553000,1,553000,0,500000,0,500000,0,0
            49948122,2216740,934893,300000,0,300000,1,300000,0,300000,0,400000,0,400000,0,500000,1,500000,1,0
            45129064,134731,58480,300000,1,300000,1,300000,-1,300000,1,400000,1,400000,1,500000,1,500000,1,0
            42027993,2025621,922672,574000,0,574000,0,574000,1,574000,1,553000,0,553000,0,500000,0,500000,1,0
            41014159,"[NULL]","[NULL]",1401000,1,1401000,1,1401000,1,1401000,1,"[NULL]",1,"[NULL]",1,2802000,1,2802000,1,0
            38159789,1428203,690001,300000,0,300000,0,300000,1,300000,0,400000,0,400000,0,500000,0,500000,0,0
            36972293,51714,18492,300000,1,300000,1,300000,1,300000,-1,400000,1,400000,1,500000,1,500000,1,0
            35894858,14272,1252,300000,0,300000,1,300000,1,300000,1,400000,1,400000,1,500000,1,500000,1,0
            33841183,1481235,685101,300000,0,300000,0,300000,1,300000,1,400000,0,400000,0,500000,0,500000,1,0
            30209881,"[NULL]","[NULL]",1328000,1,1328000,1,1328000,1,1328000,1,2253000,1,2253000,1,500000,1,500000,1,0
            30144287,1396131,585581,574000,0,574000,1,574000,0,574000,0,553000,0,553000,0,500000,1,500000,0,0
            29062133,1597555,719900,574000,0,574000,0,574000,1,574000,0,553000,1,553000,0,500000,1,500000,0,0
            """))

  # Test on eos to check that suspend states are being calculated appropriately.
  def test_wattson_suspend(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_eos_suspend.pb'),
        query="""
        INCLUDE PERFETTO MODULE wattson.system_state;
        SELECT
          duration, freq_0, idle_0, freq_1, idle_1, freq_2, idle_2, freq_3, idle_3, suspended
        FROM wattson_system_states
        LIMIT 20;
        """,
        out=Csv("""
            "duration","freq_0","idle_0","freq_1","idle_1","freq_2","idle_2","freq_3","idle_3","suspended"
            17142820416,614400,1,614400,1,614400,1,614400,1,0
            10648392546,1708800,-1,1708800,-1,1708800,-1,1708800,-1,1
            6814581846,1708800,-1,1708800,-1,1708800,-1,1708800,-1,0
            1649400745,614400,0,614400,0,614400,0,614400,0,0
            1060644743,614400,-1,614400,1,614400,1,614400,1,0
            1020504739,1363200,0,1363200,0,1363200,0,1363200,1,0
            945900007,1708800,0,1708800,0,1708800,0,1708800,0,0
            815968341,1708800,0,1708800,0,1708800,0,1708800,1,0
            812705524,1708800,1,1708800,1,1708800,1,1708800,1,0
            749998382,1363200,1,1363200,1,1363200,1,1363200,1,0
            711105920,1708800,-1,1708800,1,1708800,1,1708800,1,0
            633440914,1363200,0,1363200,0,1363200,0,1363200,0,0
            627212144,1708800,-1,1708800,0,1708800,0,1708800,0,0
            521296766,1708800,-1,1708800,0,1708800,0,1708800,-1,0
            516394271,1363200,-1,1363200,0,1363200,0,1363200,1,0
            473285192,1708800,-1,1708800,-1,1708800,0,1708800,-1,0
            461586152,1708800,0,1708800,-1,1708800,0,1708800,0,0
            435678799,864000,1,864000,1,864000,1,864000,1,0
            408802619,1708800,0,1708800,0,1708800,0,1708800,-1,0
            405787534,1708800,-1,1708800,0,1708800,0,1708800,1,0
            """))

  # Test that the device name can be extracted from the trace's metadata.
  def test_wattson_device_name(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_eos_suspend.pb'),
        query=("""
            INCLUDE PERFETTO MODULE wattson.device_name;
            select device from wattson_device
            """),
        out=Csv("""
            "device"
            "eos"
            """))

