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


class StdlibCommon(TestSuite):

  def test_thread_state_summary(self):
    return DiffTestBlueprint(
        trace=Path('../../common/synth_1.py'),
        query="""
        INCLUDE PERFETTO MODULE common.thread_states;

        SELECT
          state,
          cpu,
          dur
        FROM thread_state_summary_for_interval(
          25,
          75,
          (
            SELECT utid
            FROM thread
            WHERE name = 'init'
          )
        )
        """,
        out=Csv("""
        "state","cpu","dur"
        "Running",1,50
        "Runnable","[NULL]",25
        """))

  def test_segment_overlap_count(self):
    return DiffTestBlueprint(
        trace=TextProto(""),
        query="""
        INCLUDE PERFETTO MODULE common.segment_operations;

        WITH data(ts, dur) AS (
          VALUES
            (10, 40),
            (20, 10),
            (25, 10),
            (60, 10),
            (70, 20),
            (80, -1)
        )
        SELECT *
        FROM segment_overlap_count!(data, ts, dur)
        """,
        out=Csv("""
        "ts","value"
        10,1
        20,2
        25,3
        30,2
        35,1
        50,0
        60,1
        70,1
        80,2
        90,1
        """))

  def test_counter_window_average_simple(self):
    return DiffTestBlueprint(
        trace=TextProto(""),
        query="""
        INCLUDE PERFETTO MODULE common.counters;

        WITH data(ts, value) AS (
          VALUES
            (100, 1),
            (200, 0),
            (300, 1),
            (310, 0)
        )
        SELECT * FROM counter_window_average!(data, ts, value, 25);
      """,
        out=Csv("""
        "ts","value"
        100,0.000000
        125,1.000000
        200,1.000000
        225,0.000000
        300,0.000000
        310,0.400000
        325,0.400000
        335,0.000000
      """))

  def test_counter_window_average_complex(self):
    return DiffTestBlueprint(
        trace=TextProto(""),
        query="""
        INCLUDE PERFETTO MODULE common.counters;

        CREATE PERFETTO TABLE counter_data AS
        WITH source(ts, value) AS (
          VALUES
            (100, 5),
            (110, 10),
            (120, 100),
            (130, 10),
            (140, 50),
            (150, 0)
        )
        SELECT * FROM source;

        SELECT * FROM counter_window_average!(counter_data, ts, value, 10);

      """,
        out=Csv("""
        "ts","value"
        100,0.000000
        110,5.000000
        120,10.000000
        130,100.000000
        140,10.000000
        150,50.000000
        160,0.000000
      """))