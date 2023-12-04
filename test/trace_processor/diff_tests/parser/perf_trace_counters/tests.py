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

from python.generators.diff_tests.testing import Csv, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class PerfTraceCountersParser(TestSuite):
  # sched_switch_with_ctrs
  def test_sched_switch_with_ctrs(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        packet {
          system_info {
            utsname {
              sysname: "Linux"
              release: "5.10.0"
            }
          }
        }
        packet {
          ftrace_events {
            cpu: 4
            event: {
              timestamp: 74288080958099
              pid: 1396
              sched_switch_with_ctrs {
                prev_comm: "com.android.chrome"
                prev_pid: 1396
                cyc: 10000
                inst: 10000
                stallbm: 2000
                l3dm: 100
              }
            }
          }
        }
        packet {
          ftrace_events {
            cpu: 5
            event: {
              timestamp: 74288081958099
              pid: 1396
              sched_switch_with_ctrs {
                prev_comm: "com.android.chrome"
                prev_pid: 1396
                cyc: 20000
                inst: 10000
                stallbm: 5000
                l3dm: 200
              }
            }
          }
        }
        """),
        query="""
        SELECT 
          ts,
          dur,
          name,
          EXTRACT_ARG(arg_set_id, 'inst') AS inst,
          EXTRACT_ARG(arg_set_id, 'cycle') AS cycle
        FROM slice
        WHERE category = 'sched_switch_with_ctrs';
        """,
        out=Csv("""
        "ts","dur","name","inst","cycle"
        74288080958099,0,"ipc=1.00",10000,10000
        74288081958099,0,"ipc=0.50",10000,20000
        """))

