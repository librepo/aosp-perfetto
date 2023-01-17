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

from android.tests import DiffTestModule_Android
from atrace.tests import DiffTestModule_Atrace
from camera.tests import DiffTestModule_Camera
from chrome.tests import DiffTestModule_Chrome
from chrome.tests_scroll_jank import DiffTestModule_ChromeScrollJank
from chrome.tests_touch_gesture import DiffTestModule_ChromeTouchGesture
from chrome.tests_memory_snapshots import DiffTestModule_ChromeMemorySnapshots
from chrome.tests_rail_modes import DiffTestModule_ChromeRailModes
from chrome.tests_processes import DiffTestModule_ChromeProcesses
from cros.tests import DiffTestModule_Cros
from dynamic.tests import DiffTestModule_Dynamic
from fs.tests import DiffTestModule_Fs
from fuchsia.tests import DiffTestModule_Fuchsia
from functions.tests import DiffTestModule_Functions
from graphics.tests import DiffTestModule_Graphics
from graphics.tests_gpu_trace import DiffTestModule_GraphicsGpuTrace
from graphics.tests_drm_related_ftrace_events import DiffTestModule_GraphicsDrmRelatedFtraceEvents
from ufs.tests import DiffTestModule_Ufs
from memory.tests import DiffTestModule_Memory
from memory.tests_metrics import DiffTestModule_MemoryMetrics
from network.tests import DiffTestModule_Network
from parsing.tests import DiffTestModule_Parsing
from parsing.tests_rss_stats import DiffTestModule_ParsingRssStats
from parsing.tests_memory_counters import DiffTestModule_ParsingMemoryCounters
from performance.tests import DiffTestModule_Performance
from power.tests import DiffTestModule_Power
from power.tests_power_rails import DiffTestModule_PowerPowerRails
from power.tests_voltage_and_scaling import DiffTestModule_PowerVoltageAndScaling
from power.tests_energy_breakdown import DiffTestModule_PowerEnergyBreakdown
from process_tracking.tests import DiffTestModule_ProcessTracking
from profiling.tests import DiffTestModule_Profiling
from profiling.tests_heap_profiling import DiffTestModule_ProfilingHeapProfiling
from profiling.tests_heap_graph import DiffTestModule_ProfilingHeapGraph
from profiling.tests_metrics import DiffTestModule_ProfilingMetrics
from profiling.tests_llvm_symbolizer import DiffTestModule_ProfilingLlvmSymbolizer
from scheduler.tests import DiffTestModule_Scheduler
from smoke.tests import DiffTestModule_Smoke
from span_join.tests_outer_join import DiffTestModule_SpanJoinOuterJoin
from span_join.tests_left_join import DiffTestModule_SpanJoinLeftJoin
from span_join.tests_smoke import DiffTestModule_SpanJoinSmoke
from span_join.tests_regression import DiffTestModule_SpanJoinRegression
from startup.tests import DiffTestModule_Startup
from startup.tests_metrics import DiffTestModule_StartupMetrics
from tables.tests import DiffTestModule_Tables
from tables.tests_counters import DiffTestModule_TablesCounters
from tables.tests_sched import DiffTestModule_TablesSched
from track_event.tests import DiffTestModule_TrackEvent
from translation.tests import DiffTestModule_Translation


def fetch_all_diff_tests(index_path: str) -> List['testing.DiffTest']:
  return [
      *DiffTestModule_Android(index_path, 'android').fetch(),
      *DiffTestModule_Atrace(index_path, 'atrace').fetch(),
      *DiffTestModule_Camera(index_path, 'camera').fetch(),
      *DiffTestModule_Chrome(index_path, 'chrome').fetch(),
      *DiffTestModule_ChromeScrollJank(index_path, 'chrome',
                                       'scroll_jank').fetch(),
      *DiffTestModule_ChromeTouchGesture(index_path, 'chrome',
                                         'touch_gesture').fetch(),
      *DiffTestModule_ChromeMemorySnapshots(index_path, 'chrome',
                                            'memory_snapshots').fetch(),
      *DiffTestModule_ChromeRailModes(index_path, 'chrome',
                                      'rail_modes').fetch(),
      *DiffTestModule_ChromeProcesses(index_path, 'chrome',
                                      'processes').fetch(),
      *DiffTestModule_Cros(index_path, 'cros').fetch(),
      *DiffTestModule_Dynamic(index_path, 'dynamic').fetch(),
      *DiffTestModule_Fs(index_path, 'fs').fetch(),
      *DiffTestModule_Fuchsia(index_path, 'fuchsia').fetch(),
      *DiffTestModule_Functions(index_path, 'functions').fetch(),
      *DiffTestModule_Graphics(index_path, 'graphics').fetch(),
      *DiffTestModule_GraphicsGpuTrace(index_path, 'graphics',
                                       'gpu_trace').fetch(),
      *DiffTestModule_GraphicsDrmRelatedFtraceEvents(
          index_path, 'graphics', 'drm_related_ftrace_events').fetch(),
      *DiffTestModule_Ufs(index_path, 'ufs').fetch(),
      *DiffTestModule_Memory(index_path, 'memory').fetch(),
      *DiffTestModule_MemoryMetrics(index_path, 'memory', 'metrics').fetch(),
      *DiffTestModule_Network(index_path, 'network').fetch(),
      *DiffTestModule_Parsing(index_path, 'parsing').fetch(),
      *DiffTestModule_ParsingRssStats(index_path, 'parsing',
                                      'rss_stats').fetch(),
      *DiffTestModule_ParsingMemoryCounters(index_path, 'parsing',
                                            'memory_counters').fetch(),
      *DiffTestModule_Performance(index_path, 'performance').fetch(),
      *DiffTestModule_Power(index_path, 'power').fetch(),
      *DiffTestModule_PowerPowerRails(index_path, 'power',
                                      'power_rails').fetch(),
      *DiffTestModule_PowerVoltageAndScaling(index_path, 'power',
                                             'voltage_and_scaling').fetch(),
      *DiffTestModule_PowerEnergyBreakdown(index_path, 'power',
                                           'energy_breakdown').fetch(),
      *DiffTestModule_ProcessTracking(index_path, 'process_tracking').fetch(),
      *DiffTestModule_Profiling(index_path, 'profiling').fetch(),
      *DiffTestModule_ProfilingHeapProfiling(index_path, 'profiling',
                                             'heap_profiling').fetch(),
      *DiffTestModule_ProfilingHeapGraph(index_path, 'profiling',
                                         'heap_graph').fetch(),
      *DiffTestModule_ProfilingMetrics(index_path, 'profiling',
                                       'metrics').fetch(),
      *DiffTestModule_ProfilingLlvmSymbolizer(index_path, 'profiling',
                                              'llvm_symbolizer').fetch(),
      *DiffTestModule_Scheduler(index_path, 'scheduler').fetch(),
      *DiffTestModule_Smoke(index_path, 'smoke').fetch(),
      *DiffTestModule_SpanJoinOuterJoin(index_path, 'span_join',
                                        'outer_join').fetch(),
      *DiffTestModule_SpanJoinLeftJoin(index_path, 'span_join',
                                       'left_join').fetch(),
      *DiffTestModule_SpanJoinSmoke(index_path, 'span_join', 'smoke').fetch(),
      *DiffTestModule_SpanJoinRegression(index_path, 'span_join',
                                         'regression').fetch(),
      *DiffTestModule_Startup(index_path, 'startup').fetch(),
      *DiffTestModule_StartupMetrics(index_path, 'startup', 'metrics').fetch(),
      *DiffTestModule_Tables(index_path, 'tables').fetch(),
      *DiffTestModule_TablesCounters(index_path, 'tables', 'counters').fetch(),
      *DiffTestModule_TablesSched(index_path, 'tables', 'sched').fetch(),
      *DiffTestModule_TrackEvent(index_path, 'track_event').fetch(),
      *DiffTestModule_Translation(index_path, 'translation').fetch(),
  ]
