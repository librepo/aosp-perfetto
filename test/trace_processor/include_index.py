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
from typing import Dict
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


def fetch_all_parametrized_tests() -> Dict[str, 'testing.ParametrizedTests']:
  test_params = {}
  test_params['android'] = Test_Android().fetch_tests_params()
  test_params['atrace'] = Test_Atrace().fetch_tests_params()
  test_params['camera'] = Test_Camera().fetch_tests_params()
  test_params['chrome'] = Test_Chrome().fetch_tests_params()
  test_params['cros'] = Test_Cros().fetch_tests_params()
  test_params['dynamic'] = Test_Dynamic().fetch_tests_params()
  test_params['fs'] = Test_Fs().fetch_tests_params()
  test_params['fuchsia'] = Test_Fuchsia().fetch_tests_params()
  test_params['functions'] = Test_Functions().fetch_tests_params()
  test_params['graphics'] = Test_Graphics().fetch_tests_params()
  test_params['ufs'] = Test_Ufs().fetch_tests_params()
  test_params['memory'] = Test_Memory().fetch_tests_params()
  test_params['network'] = Test_Network().fetch_tests_params()
  test_params['parsing'] = Test_Parsing().fetch_tests_params()
  test_params['performance'] = Test_Performance().fetch_tests_params()
  test_params['power'] = Test_Power().fetch_tests_params()
  test_params['process_tracking'] = Test_Process_tracking().fetch_tests_params()
  test_params['profiling'] = Test_Profiling().fetch_tests_params()
  test_params['scheduler'] = Test_Scheduler().fetch_tests_params()
  test_params['smoke'] = Test_Smoke().fetch_tests_params()
  test_params['span_join'] = Test_Span_join().fetch_tests_params()
  test_params['startup'] = Test_Startup().fetch_tests_params()
  test_params['tables'] = Test_Tables().fetch_tests_params()
  test_params['track_event'] = Test_Track_event().fetch_tests_params()
  test_params['translation'] = Test_Translation().fetch_tests_params()
  return test_params
