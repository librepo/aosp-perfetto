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
from python.generators.diff_tests.testing import Csv, Json, TextProto, BinaryProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite
from google.protobuf import text_format


class Threads(TestSuite):

  def test_tid_to_utid(self):
    return DiffTestBlueprint(
        trace=Path('trace.py'),
        query="""
        SELECT import('common.threads');

        SELECT tid_to_utid(4) AS utid;
      """,
        out=Csv("""
        "utid"
        3
      """))

  def test_pid_to_upid(self):
    return DiffTestBlueprint(
        trace=Path('trace.py'),
        query="""
        SELECT import('common.threads');

        SELECT pid_to_upid(3) AS upid;
      """,
        out=Csv("""
        "upid"
        2
      """))
