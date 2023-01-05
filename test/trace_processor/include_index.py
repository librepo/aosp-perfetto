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
from typing import List
from python.generators.diff_tests import testing

from android.index import Test_Android
from atrace.index import Test_Atrace
from camera.index import Test_Camera
from chrome.index import Test_Chrome
from cros.index import Test_Cros
from dynamic.index import Test_Dynamic
from fs.index import Test_Fs
from fuchsia.index import Test_Fuchsia
from functions.index import Test_Functions
from graphics.index import Test_Graphics
from ufs.index import Test_Ufs
from memory.index import Test_Memory
from network.index import Test_Network
from parsing.index import Test_Parsing
from performance.index import Test_Performance
from power.index import Test_Power
from process_tracking.index import Test_Process_tracking
from profiling.index import Test_Profiling
from scheduler.index import Test_Scheduler
from smoke.index import Test_Smoke
from span_join.index import Test_Span_join
from startup.index import Test_Startup
from tables.index import Test_Tables
from track_event.index import Test_Track_event
from translation.index import Test_Translation


def fetch_all_parametrized_tests(include_index_path: str
                                ) -> List['testing.ParametrizedTest']:
  test_params = []
  test_params.extend(
      Test_Android(include_index_path, 'android').fetch_tests_params())
  test_params.extend(
      Test_Atrace(include_index_path, 'atrace').fetch_tests_params())
  test_params.extend(
      Test_Camera(include_index_path, 'camera').fetch_tests_params())
  test_params.extend(
      Test_Chrome(include_index_path, 'chrome').fetch_tests_params())
  test_params.extend(Test_Cros(include_index_path, 'cros').fetch_tests_params())
  test_params.extend(
      Test_Dynamic(include_index_path, 'dynamic').fetch_tests_params())
  test_params.extend(Test_Fs(include_index_path, 'fs').fetch_tests_params())
  test_params.extend(
      Test_Fuchsia(include_index_path, 'fuchsia').fetch_tests_params())
  test_params.extend(
      Test_Functions(include_index_path, 'functions').fetch_tests_params())
  test_params.extend(
      Test_Graphics(include_index_path, 'graphics').fetch_tests_params())
  test_params.extend(Test_Ufs(include_index_path, 'ufs').fetch_tests_params())
  test_params.extend(
      Test_Memory(include_index_path, 'memory').fetch_tests_params())
  test_params.extend(
      Test_Network(include_index_path, 'network').fetch_tests_params())
  test_params.extend(
      Test_Parsing(include_index_path, 'parsing').fetch_tests_params())
  test_params.extend(
      Test_Performance(include_index_path, 'performance').fetch_tests_params())
  test_params.extend(
      Test_Power(include_index_path, 'power').fetch_tests_params())
  test_params.extend(
      Test_Process_tracking(include_index_path,
                            'process_tracking').fetch_tests_params())
  test_params.extend(
      Test_Profiling(include_index_path, 'profiling').fetch_tests_params())
  test_params.extend(
      Test_Scheduler(include_index_path, 'scheduler').fetch_tests_params())
  test_params.extend(
      Test_Smoke(include_index_path, 'smoke').fetch_tests_params())
  test_params.extend(
      Test_Span_join(include_index_path, 'span_join').fetch_tests_params())
  test_params.extend(
      Test_Startup(include_index_path, 'startup').fetch_tests_params())
  test_params.extend(
      Test_Tables(include_index_path, 'tables').fetch_tests_params())
  test_params.extend(
      Test_Track_event(include_index_path, 'track_event').fetch_tests_params())
  test_params.extend(
      Test_Translation(include_index_path, 'translation').fetch_tests_params())
  return test_params
