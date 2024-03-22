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
  all_system_states_query = ("""
      INCLUDE PERFETTO MODULE wattson.system_state;
      SELECT * FROM wattson_system_states;
       """)

  def test_wattson_device_specific_attributes(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_dsu_pmu.pb'),
        query=("""
            CREATE OR REPLACE PERFETTO TABLE wattson_run_specific_attributes AS
            SELECT
                0 AS CPU0_deep_idle_offset_ns,
                0 AS CPU1_deep_idle_offset_ns,
                0 AS CPU2_deep_idle_offset_ns,
                0 AS CPU3_deep_idle_offset_ns,
                0 AS CPU4_deep_idle_offset_ns,
                0 AS CPU5_deep_idle_offset_ns,
                200000 AS CPU6_deep_idle_offset_ns,
                200000 AS CPU7_deep_idle_offset_ns,
                362426061658 AS start_time_ns,
                5067704349 AS dur_ns;

            INCLUDE PERFETTO MODULE wattson.system_state;
            SELECT * FROM wattson_system_states;
             """),
        out=Path('wattson_device_specific_attributes.out'))

  def test_wattson_dsu_pmu(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_dsu_pmu.pb'),
        query=self.all_system_states_query,
        out=Path('wattson_dsu_pmu.out'))

  def test_wattson_suspend(self):
    return DiffTestBlueprint(
        trace=DataPath('wattson_eos_suspend.pb'),
        query=self.all_system_states_query,
        out=Path('wattson_eos_suspend.out'))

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
