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

import {isEnumValue} from '../../../base/object_utils';
import {splitLines} from '../../../base/string_utils';
import protos from '../../../protos';
import {
  RecordConfigSection,
  RecordConfigProbe,
  bindToSimpleDataSource,
} from './config_interfaces';
import {FTRACE_DS, TraceConfigBuilder} from './trace_config_builder';
import {EnumMultiselect} from './widgets/multiselect';
import {POLL_INTERVAL_SLIDER, Slider} from './widgets/slider';
import {Textarea} from './widgets/textarea';
import {Toggle} from './widgets/toggle';

export function androidRecordSection(): RecordConfigSection {
  return {
    id: 'android',
    title: 'Android apps & svcs',
    subtitle: 'Android-specific data sources',
    icon: 'android',
    probes: [
      atrace(),
      logcat(),
      frameTimeline(),
      gameInterventions(),
      netTracing(),
      statsdAtoms(),
    ],
  };
}

function atrace(): RecordConfigProbe {
  const self = {
    id: 'atrace',
    title: 'Atrace userspace annotations',
    image: 'rec_atrace.png',
    description:
      'Enables C++ / Java codebase annotations (ATRACE_BEGIN() / os.Trace())',
    settings: {
      categories: new EnumMultiselect<string>({
        options: new Map(
          Object.entries(ATRACE_CATEGORIES).map(([id, name]) => [
            `${id}: ${name}`,
            id,
          ]),
        ),
      }),
      allApps: new Toggle({
        title: 'Record events from all Android apps and services',
        cssClass: '.thin',
      }),
    },
    save: function (tc: TraceConfigBuilder) {
      const s = self.settings;
      tc.addAtraceCategories(...s.categories.selectedValues());
      if (s.allApps.enabled) {
        tc.addAtraceApps('*');
      }
      if (s.categories.selectedKeys().length > 0 || s.allApps.enabled) {
        tc.addFtraceEvents('ftrace/print');
      }
    },
    load: function (tc: TraceConfigBuilder): boolean {
      // TODO here.
      return (
        tc.getDataSource(FTRACE_DS)?.ftraceConfig?.atraceCategories !==
        undefined
      );
    },
  };
  return self;
}

function logcat(): RecordConfigProbe {
  const DS_NAME = 'android.log';
  const self = {
    id: 'logcat',
    title: 'Event log (logcat)',
    image: 'rec_logcat.png',
    description:
      'Streams the event log into the trace. If no buffer filter is ' +
      'specified, all buffers are selected.',
    settings: {
      buffers: new EnumMultiselect<protos.AndroidLogId>({
        options: new Map(
          Object.entries({
            'Crash': protos.AndroidLogId.LID_CRASH,
            'Main': protos.AndroidLogId.LID_DEFAULT,
            'Binary events': protos.AndroidLogId.LID_EVENTS,
            'Kernel': protos.AndroidLogId.LID_KERNEL,
            'Radio': protos.AndroidLogId.LID_RADIO,
            'Security': protos.AndroidLogId.LID_SECURITY,
            'Stats': protos.AndroidLogId.LID_STATS,
            'System': protos.AndroidLogId.LID_SYSTEM,
          }),
        ),
      }),
    },
    save: function (tc: TraceConfigBuilder) {
      const logIds = self.settings.buffers.selectedValues();
      tc.addDataSource('android.log').androidLogConfig = {
        logIds: logIds.length > 0 ? logIds : undefined,
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      // TODO here.
      return tc.hasDataSource(DS_NAME);
    },
  };
  return self;
}

function frameTimeline(): RecordConfigProbe {
  const self = {
    id: 'android_frame_timeline',
    title: 'Frame timeline',
    description:
      'Records expected/actual frame timings from surface_flinger.' +
      'Requires Android 12 (S) or above.',
    docsLink: 'https://perfetto.dev/docs/data-sources/frametimeline',
    ...bindToSimpleDataSource('android.surfaceflinger.frametimeline'),
  };
  return self;
}

function gameInterventions(): RecordConfigProbe {
  const self = {
    id: 'android_game_interventions',
    title: 'Game intervention list',
    description:
      'List game modes and interventions. Requires Android 13 (T) or above.',
    docsLink:
      'https://perfetto.dev/docs/data-sources/android-game-intervention-list',
    ...bindToSimpleDataSource('android.game_interventions'),
  };
  return self;
}

function netTracing(): RecordConfigProbe {
  const DS_NAME = 'android.network_packets';
  const self = {
    id: 'network_tracing',
    title: 'Network Tracing',
    description:
      'Records detailed information on network packets. ' +
      'Requires Android 14 (U) or above',
    settings: {pollMs: new Slider(POLL_INTERVAL_SLIDER)},
    save: function (tc: TraceConfigBuilder) {
      tc.addDataSource(DS_NAME).networkPacketTraceConfig = {
        pollMs: self.settings.pollMs.value,
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      const cfg = tc.getDataSource(DS_NAME);
      if (cfg === undefined) return false;
      self.settings.pollMs.setValue(cfg.networkPacketTraceConfig?.pollMs);
      return true;
    },
  };
  return self;
}

function statsdAtoms(): RecordConfigProbe {
  const DS_NAME = 'android.statsd';
  const self = {
    id: 'statsd',
    title: 'StatsD atoms',
    description: 'Record instances of statsd atoms to the Statsd Atoms track.',
    docsLink:
      'https://cs.android.com/android/platform/superproject/main/+/main:frameworks/proto_logging/stats/atoms.proto',
    settings: {
      pushAtoms: new EnumMultiselect<protos.AtomId>({
        title: 'Push atoms',
        options: new Map(
          Object.entries(protos.AtomId)
            .filter(([_, v]) => typeof v === 'number' && v > 2 && v < 9999)
            .map(([k, v]) => [k, v as protos.AtomId]),
        ),
      }),
      rawPushIds: new Textarea({
        placeholder:
          'Add raw pushed atoms IDs, one per line, e.g.:\n' + '818\n' + '819',
      }),
      pullAtoms: new EnumMultiselect<protos.AtomId>({
        title: 'Pull atoms',
        options: new Map(
          Object.entries(protos.AtomId)
            .filter(([_, v]) => typeof v === 'number' && v > 10000 && v < 99999)
            .map(([k, v]) => [k, v as protos.AtomId]),
        ),
      }),
      rawPullIds: new Textarea({
        placeholder:
          'Add raw pulled atom IDs, one per line, e.g.:\n10063\n10064\n',
      }),
      pullInterval: new Slider({...POLL_INTERVAL_SLIDER, default: 5000}),
      pullPkg: new Textarea({
        placeholder:
          'Add pulled atom packages, one per line, e.g.:\n' +
          'com.android.providers.telephony',
      }),
    },
    save: function (tc: TraceConfigBuilder) {
      const s = self.settings;
      const pkg = splitLines(s.pullPkg.text);
      const pullIds = s.pullAtoms.selectedValues();
      const rawPullIds = splitLines(s.rawPullIds.text).map((l) =>
        parseInt(l.trim()),
      );
      const hasPull = pullIds.length > 0 && rawPullIds.length > 0;
      tc.addDataSource(DS_NAME).statsdTracingConfig = {
        pushAtomId: s.pushAtoms.selectedValues(),
        rawPushAtomId: splitLines(s.rawPushIds.text).map((l) =>
          parseInt(l.trim()),
        ),
        pullConfig: hasPull
          ? [
              {
                pullAtomId: pullIds,
                rawPullAtomId: rawPullIds,
                pullFrequencyMs: s.pullInterval.value,
                packages: pkg.length > 0 ? pkg : undefined,
              },
            ]
          : undefined,
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      // TODO here.
      return tc.hasDataSource(DS_NAME);
    },
  };
  return self;
}

const ATRACE_CATEGORIES = {
  adb: 'ADB',
  aidl: 'AIDL calls',
  am: 'Activity Manager',
  audio: 'Audio',
  binder_driver: 'Binder Kernel driver',
  binder_lock: 'Binder global lock trace',
  bionic: 'Bionic C library',
  camera: 'Camera',
  dalvik: 'ART & Dalvik',
  database: 'Database',
  gfx: 'Graphics',
  hal: 'Hardware Modules',
  input: 'Input',
  network: 'Network',
  nnapi: 'Neural Network API',
  pm: 'Package Manager',
  power: 'Power Management',
  res: 'Resource Loading',
  rro: 'Resource Overlay',
  rs: 'RenderScript',
  sm: 'Sync Manager',
  ss: 'System Server',
  vibrator: 'Vibrator',
  video: 'Video',
  view: 'View System',
  webview: 'WebView',
  wm: 'Window Manager',
};
