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


class PerfettoFiltering(TestSuite):

  def test_base_sanity(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_base_ge_null(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE ts >= NULL
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        """))

  def test_base_is_not_num(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE name IS NOT 3
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_base_is_num(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE name IS 3
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        """))

  def test_base_is_not_string(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE name IS NOT "cheese"
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_base_int_with_double(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE ts >= 1.5
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_base_string_ge_num(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE name >= 1.5
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_int_is_less_than_text(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE ts < "cheese"
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))

  def test_string_more(self):
    return DiffTestBlueprint(
        trace=DataPath('example_android_trace_30s.pb'),
        query="""
        SELECT 
          ts 
        FROM slice 
        WHERE ts < "cheese"
        LIMIT 1;
        """,
        out=Csv("""
        "ts"
        70889235757
        """))
