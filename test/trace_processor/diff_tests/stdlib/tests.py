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


# Smoke tests for the entire stdlib. These tests load a trace and then import the entire stdlib to check that it's well-formed.
class StdlibSmoke(TestSuite):

  def test_empty_file(self):
    return DiffTestBlueprint(
        trace=TextProto(''),
        query="""
        INCLUDE PERFETTO MODULE *;

        -- Ensure that the import worked.
        
        """,
        out=Csv("""
        "result"
        1
        """))

  def test_android_example(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb.gz'),
        query="""
        INCLUDE PERFETTO MODULE *;

        SELECT 1 as result;
        """,
        out=Csv("""
        "result"
        1
        """))

  def test_chrome_example(self):
    return DiffTestBlueprint(
        trace=DataPath('chrome_example_wikipedia.perfetto_trace.gz'),
        query="""
        INCLUDE PERFETTO MODULE *;

        SELECT 1 as result;
        """,
        out=Csv("""
        "result"
        1
        """))
