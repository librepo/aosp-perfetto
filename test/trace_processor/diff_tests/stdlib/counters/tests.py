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

from python.generators.diff_tests.testing import DataPath
from python.generators.diff_tests.testing import Csv, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class StdlibCounterIntervals(TestSuite):

  def test_intervals_counter_leading(self):
    return DiffTestBlueprint(
        trace=DataPath('counters.json'),
        query="""
        INCLUDE PERFETTO MODULE counters.intervals;

        WITH
          foo AS (
            SELECT 0 AS id, 0 AS ts, 10 AS value, 1 AS track_id
            UNION ALL
            SELECT 1 AS id, 0 AS ts, 10 AS value, 2 AS track_id
            UNION ALL
            SELECT 2 AS id, 10 AS ts, 10 AS value, 1 AS track_id
            UNION ALL
            SELECT 3 AS id, 10 AS ts, 20 AS value, 2 AS track_id
            UNION ALL
            SELECT 4 AS id, 20 AS ts, 30 AS value, 1 AS track_id
          )
        SELECT * FROM counter_leading_intervals !(foo);
        """,
        out=Csv("""
        "id","ts","dur","track_id","value","next_value","delta_value"
        0,0,20,1,10,30,"[NULL]"
        4,20,19980,1,30,"[NULL]",20
        1,0,10,2,10,20,"[NULL]"
        3,10,19990,2,20,"[NULL]",10
        """))


class StdlibCounterDelta(TestSuite):

  def test_counter_delta(self):
    return DiffTestBlueprint(
        trace=DataPath('simpleperf/perf_with_add_counter.data'),
        query="""
        INCLUDE PERFETTO MODULE counters.delta;
        SELECT track_id, ts, dur, cast_int!(delta) AS delta
        FROM counter_delta
        ORDER BY track_id, ts;
        """,
        out=Csv("""
        "track_id","ts","dur","delta"
        0,163881994146395,871130,1011567
        0,163881995017525,26038,7551
        0,163881995043563,16886,7080
        0,163881995060449,22834,14742
        0,163881995083283,64218,40272
        0,163881995147501,83322,89368
        0,163881995230823,115778,122439
        0,163881995346601,143104,152310
        0,163881995489705,117859,175099
        0,163881995607564,125987,191017
        0,163881995733551,1000249063,219490
        1,163881994146395,871130,1188389
        1,163881995017525,26038,1953
        1,163881995043563,16886,2940
        1,163881995060449,22834,7858
        1,163881995083283,64218,30457
        1,163881995147501,83322,68332
        1,163881995230823,115778,87058
        1,163881995346601,143104,130151
        1,163881995489705,117859,140443
        1,163881995607564,125987,157031
        1,163881995733551,1000249063,233619
        """))
