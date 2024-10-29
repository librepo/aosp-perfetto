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

import comAndroidGpuWorkPeriod from '../plugins/com.android.GpuWorkPeriod';
import comGooglePixelMemory from '../plugins/com.google.PixelMemory';
import devPerfettoAndroidBinderViz from '../plugins/dev.perfetto.AndroidBinderViz';
import devPerfettoAndroidClientServer from '../plugins/dev.perfetto.AndroidClientServer';
import devPerfettoAndroidCujs from '../plugins/dev.perfetto.AndroidCujs';
import devPerfettoAndroidDmabuf from '../plugins/dev.perfetto.AndroidDmabuf';
import devPerfettoAndroidLog from '../plugins/dev.perfetto.AndroidLog';
import devPerfettoAndroidLongBatteryTracing from '../plugins/dev.perfetto.AndroidLongBatteryTracing';
import devPerfettoAndroidNetwork from '../plugins/dev.perfetto.AndroidNetwork';
import devPerfettoAndroidPerf from '../plugins/dev.perfetto.AndroidPerf';
import devPerfettoAndroidPerfTraceCounters from '../plugins/dev.perfetto.AndroidPerfTraceCounters';
import devPerfettoAndroidStartup from '../plugins/dev.perfetto.AndroidStartup';
import devPerfettoAsyncSlices from '../plugins/dev.perfetto.AsyncSlices';
import devPerfettoBookmarkletApi from '../plugins/dev.perfetto.BookmarkletApi';
import devPerfettoCoreCommands from '../core_plugins/commands';
import devPerfettoCounter from '../plugins/dev.perfetto.Counter';
import devPerfettoCpuFreq from '../plugins/dev.perfetto.CpuFreq';
import devPerfettoCpuProfile from '../plugins/dev.perfetto.CpuProfile';
import devPerfettoCpuSlices from '../plugins/dev.perfetto.CpuSlices';
import devPerfettoCriticalPath from '../plugins/dev.perfetto.CriticalPath';
import devPerfettoDebugTracks from '../plugins/dev.perfetto.Debug';
import devPerfettoDeeplinkQuerystring from '../plugins/dev.perfetto.DeeplinkQuerystring';
import devPerfettoExampleTraces from '../core_plugins/example_traces';
import devPerfettoFrames from '../plugins/dev.perfetto.Frames';
import devPerfettoFtrace from '../plugins/dev.perfetto.Ftrace';
import devPerfettoGlobalGroups from '../core_plugins/global_groups';
import devPerfettoHeapProfile from '../plugins/dev.perfetto.HeapProfile';
import devPerfettoLargeScreensPerf from '../plugins/dev.perfetto.LargeScreensPerf';
import devPerfettoPerfSamplesProfile from '../plugins/dev.perfetto.PerfSamplesProfile';
import devPerfettoPinAndroidPerfMetrics from '../plugins/dev.perfetto.PinAndroidPerfMetrics';
import devPerfettoPinSysUITracks from '../plugins/dev.perfetto.PinSysUITracks';
import devPerfettoProcess from '../plugins/dev.perfetto.Process';
import devPerfettoProcessSummary from '../plugins/dev.perfetto.ProcessSummary';
import devPerfettoProcessThreadGroups from '../plugins/dev.perfetto.ProcessThreadGroups';
import devPerfettoRestorePinnedTracks from '../plugins/dev.perfetto.RestorePinnedTracks';
import devPerfettoSched from '../plugins/dev.perfetto.Sched';
import devPerfettoScreenshots from '../plugins/dev.perfetto.Screenshots';
import devPerfettoThread from '../plugins/dev.perfetto.Thread';
import devPerfettoThreadState from '../plugins/dev.perfetto.ThreadState';
import devPerfettoTimelineSync from '../plugins/dev.perfetto.TimelineSync';
import devPerfettoTraceMetadata from '../plugins/dev.perfetto.TraceMetadata';
import devPerfettoTrackUtils from '../core_plugins/track_utils';
import orgChromiumChromeCriticalUserInteractions from '../plugins/org.chromium.ChromeCriticalUserInteractions';
import orgKernelLinuxKernelSubsystems from '../plugins/org.kernel.LinuxKernelSubsystems';
import orgKernelSuspendResumeLatency from '../plugins/org.kernel.SuspendResumeLatency';
import {PerfettoPlugin, PerfettoPluginStatic} from '../public/plugin';

// Plugins in this list will run by default when users boot up the UI.
// Users may choose to enable plugins which are not in this list, but they will
// need to do this manually.
// In order to get a plugin into this list it must:
// - Use only the available plugin API (no hacks).
// - Follow naming conventions for tracks and plugins.
// - Not directly rely on any other plugins.
// - Be approved by one of Perfetto UI owners.
export const defaultPlugins: PerfettoPluginStatic<PerfettoPlugin>[] = [
  comAndroidGpuWorkPeriod,
  comGooglePixelMemory,
  devPerfettoAndroidBinderViz,
  devPerfettoAndroidClientServer,
  devPerfettoAndroidCujs,
  devPerfettoAndroidDmabuf,
  devPerfettoAndroidLog,
  devPerfettoAndroidLongBatteryTracing,
  devPerfettoAndroidNetwork,
  devPerfettoAndroidPerf,
  devPerfettoAndroidPerfTraceCounters,
  devPerfettoAndroidStartup,
  devPerfettoAsyncSlices,
  devPerfettoBookmarkletApi,
  devPerfettoCoreCommands,
  devPerfettoCounter,
  devPerfettoCpuFreq,
  devPerfettoCpuProfile,
  devPerfettoCpuSlices,
  devPerfettoCriticalPath,
  devPerfettoDebugTracks,
  devPerfettoDeeplinkQuerystring,
  devPerfettoExampleTraces,
  devPerfettoFrames,
  devPerfettoFtrace,
  devPerfettoGlobalGroups,
  devPerfettoHeapProfile,
  devPerfettoLargeScreensPerf,
  devPerfettoPerfSamplesProfile,
  devPerfettoPinAndroidPerfMetrics,
  devPerfettoPinSysUITracks,
  devPerfettoProcess,
  devPerfettoProcessSummary,
  devPerfettoProcessThreadGroups,
  devPerfettoRestorePinnedTracks,
  devPerfettoSched,
  devPerfettoScreenshots,
  devPerfettoThread,
  devPerfettoThreadState,
  devPerfettoTimelineSync,
  devPerfettoTraceMetadata,
  devPerfettoTrackUtils,
  orgChromiumChromeCriticalUserInteractions,
  orgKernelLinuxKernelSubsystems,
  orgKernelSuspendResumeLatency,
];
