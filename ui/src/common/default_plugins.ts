// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// The list of plugins which are enabled by default.
export const defaultPlugins = [
  'dev.perfetto.AndroidBinderVizPlugin',
  'dev.perfetto.AndroidClientServer',
  'dev.perfetto.AndroidCujs',
  'dev.perfetto.AndroidLongBatteryTracing',
  'dev.perfetto.AndroidNetwork',
  'dev.perfetto.AndroidPerf',
  'dev.perfetto.AndroidPerfTraceCounters',
  'dev.perfetto.CoreCommands',
  'dev.perfetto.LargeScreensPerf',
  'perfetto.AndroidLog',
  'perfetto.Annotation',
  'perfetto.AsyncSlices',
  'perfetto.CriticalUserInteraction',
  'perfetto.ChromeScrollJank',
  'perfetto.ChromeSlices',
  'perfetto.Counter',
  'perfetto.CpuFreq',
  'perfetto.CpuProfile',
  'perfetto.CpuSlices',
  'perfetto.CustomSqlTrack',
  'perfetto.DebugSlices',
  'perfetto.Flows',
  'perfetto.Frames',
  'perfetto.FtraceRaw',
  'perfetto.HeapProfile',
  'perfetto.NullTrack',
  'perfetto.PerfSamplesProfile',
  'perfetto.PivotTable',
  'perfetto.ProcessSummary',
  'perfetto.Sched',
  'perfetto.Screenshots',
  'perfetto.ThreadState',
  'perfetto.VisualisedArgs',
];
