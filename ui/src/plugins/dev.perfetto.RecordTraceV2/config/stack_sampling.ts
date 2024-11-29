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

import {splitLines} from '../../../base/string_utils';
import protos from '../../../protos';
import {RecordConfigProbe, RecordConfigSection} from './config_interfaces';
import {TraceConfigBuilder} from './trace_config_builder';
import {Slider} from './widgets/slider';
import {Textarea} from './widgets/textarea';

export function stackSamplingRecordSection(): RecordConfigSection {
  return {
    id: 'stack_sampling',
    title: 'Stack sampling',
    subtitle: 'Lightweight cpu profiling',
    icon: 'full_stacked_bar_chart',
    probes: [tracedPerf()],
  };
}

function tracedPerf(): RecordConfigProbe {
  const DS_NAME = 'linux.perf';
  const self = {
    id: 'traced_perf',
    title: 'Callstack sampling',
    image: 'rec_profiling.png',
    description:
      'Periodically records the current callstack (chain of ' +
      'function calls) of processes.',
    settings: {
      samplingFreq: new Slider({
        title: 'Sampling frequency',
        cssClass: '.thin',
        default: 100,
        values: [1, 10, 50, 100, 250, 500, 1000],
        unit: 'Hz',
      }),
      procs: new Textarea({
        placeholder:
          'Filters for processes to profile, one per line e.g.' +
          'com.android.phone\nlmkd\ncom.android.webview:sandboxed_process*',
      }),
    },
    save: function (tc: TraceConfigBuilder) {
      const s = self.settings;
      const pkgs = splitLines(s.procs.text);
      tc.addDataSource(DS_NAME).perfEventConfig = {
        timebase: {
          frequency: s.samplingFreq.value,
          timestampClock: protos.PerfEvents.PerfClock.PERF_CLOCK_BOOTTIME,
        },
        callstackSampling: {
          scope:
            pkgs.length > 0
              ? {
                  targetCmdline: pkgs,
                }
              : undefined,
        },
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      // TODO here
      return tc.hasDataSource(DS_NAME);
    },
  };
  return self;
}
