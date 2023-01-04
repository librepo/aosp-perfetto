#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
from typing import List, Dict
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


def run_all_tests() -> Dict[str, 'testing.TestParams']:
  test_params = {}
  test_params.update(Test_Android().run_tests())
  test_params.update(Test_Atrace().run_tests())
  test_params.update(Test_Camera().run_tests())
  test_params.update(Test_Chrome().run_tests())
  test_params.update(Test_Cros().run_tests())
  test_params.update(Test_Dynamic().run_tests())
  test_params.update(Test_Fs().run_tests())
  test_params.update(Test_Fuchsia().run_tests())
  test_params.update(Test_Functions().run_tests())
  test_params.update(Test_Graphics().run_tests())
  test_params.update(Test_Ufs().run_tests())
  test_params.update(Test_Memory().run_tests())
  test_params.update(Test_Network().run_tests())
  test_params.update(Test_Parsing().run_tests())
  test_params.update(Test_Performance().run_tests())
  test_params.update(Test_Power().run_tests())
  test_params.update(Test_Process_tracking().run_tests())
  test_params.update(Test_Profiling().run_tests())
  test_params.update(Test_Scheduler().run_tests())
  test_params.update(Test_Smoke().run_tests())
  test_params.update(Test_Span_join().run_tests())
  test_params.update(Test_Startup().run_tests())
  test_params.update(Test_Tables().run_tests())
  test_params.update(Test_Track_event().run_tests())
  test_params.update(Test_Translation().run_tests())
  return test_params
