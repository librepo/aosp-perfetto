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

from python.generators.diff_tests.testing import DataPath
from python.generators.diff_tests.testing import Csv
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class PerfTextParser(TestSuite):

  def test_perf_text_smoke(self):
    return DiffTestBlueprint(
        trace=DataPath('trace_processor_perf_as_text.txt'),
        query="""
          INCLUDE PERFETTO MODULE stacks.cpu_profiling;

          SELECT *
          FROM cpu_profiling_summary_tree
          LIMIT 10
        """,
        out=Csv('''
          "id","parent_id","name","mapping_name","source_file","line_number","self_count","cumulative_count"
          0,"[NULL]","_start","/usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2","[NULL]","[NULL]",1,2
          1,0,"[unknown]","[unknown]","[NULL]","[NULL]",1,1
          2,"[NULL]","_dl_start","/usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2","[NULL]","[NULL]",1,1
          3,"[NULL]","_dl_start_user","/usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2","[NULL]","[NULL]",0,16
          4,3,"_dl_start","/usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2","[NULL]","[NULL]",2,5
          5,4,"[unknown]","[unknown]","[NULL]","[NULL]",3,3
          6,"[NULL]","[unknown]","[unknown]","[NULL]","[NULL]",0,27
          7,6,"[unknown]","[unknown]","[NULL]","[NULL]",0,3
          8,7,"__GI___tunables_init","/usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2","[NULL]","[NULL]",1,2
          9,8,"[unknown]","[unknown]","[NULL]","[NULL]",1,1
        '''))
