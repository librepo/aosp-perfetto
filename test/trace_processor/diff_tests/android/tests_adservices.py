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

from python.generators.diff_tests.testing import Path, Metric
from python.generators.diff_tests.testing import Csv, Json, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class AndroidAdservices(TestSuite):

  def test_android_adservices_select_ads(self):
    """Test to check for adservices output."""
    return DiffTestBlueprint(
        trace=TextProto(
            r"""
        packet {
            ftrace_events {
            cpu: 1
                event {
                    timestamp: 2000
                    pid: 1
                    print {
                        buf: "C|1000|RunOnDeviceAdSelection|1\n"
                    }
                }
            }
        }    
        """
        ),
        query="""
        SELECT start_time, end_time, latency FROM adservices_output;
        """,
        out=Csv(
            """
        "start_time","end_time","latency"
        8429849715435,8430068335248,218619813
        8456613808830,8456772093013,158284183
        """
        ),
    )
