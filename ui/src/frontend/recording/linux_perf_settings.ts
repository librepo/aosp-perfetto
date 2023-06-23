// Copyright (C) 2023 The Android Open Source Project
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

import m from 'mithril';

import {
  Probe,
  ProbeAttrs,
  Slider,
  SliderAttrs,
  Textarea,
  TextareaAttrs,
} from '../record_widgets';

import {RecordingSectionAttrs} from './recording_sections';

export interface LinuxPerfConfiguration {
  targets: string[];
}

export class LinuxPerfSettings implements
    m.ClassComponent<RecordingSectionAttrs> {
  config = {targets: []} as LinuxPerfConfiguration;
  view({attrs}: m.CVnode<RecordingSectionAttrs>) {
    return m(
        `.record-section${attrs.cssClass}`,
        m(
            Probe,
            {
              title: 'Trace Perf Stack Sampling',
              img: 'rec_profiling.png',
              descr: `Lightweight polling of the stack using 
            trace_perf/linux.perf.`,
              setEnabled: (cfg, val) => cfg.tracePerf = val,
              isEnabled: (cfg) => cfg.tracePerf,
            } as ProbeAttrs,
            m(Slider, {
              title: 'Sampling Frequency',
              cssClass: '.thin',
              values: [10, 20, 30, 40, 50, 60, 70, 80, 90, 100],
              unit: 'hz',
              set: (cfg, val) => cfg.timebaseFrequency = val,
              get: (cfg) => cfg.timebaseFrequency,
            } as SliderAttrs),
            m(Textarea, {
              placeholder: 'Apps to profile, one per line, e.g.:\n' +
                  'com.android.phone\n' +
                  'lmkd\n' +
                  'com.android.nfc',
              cssClass: '.atrace-apps-list',
              set: (cfg, val) => {
                cfg.targetCmdLine = val.split('\n');
              },
              get: (cfg) => cfg.targetCmdLine.join('\n'),
            } as TextareaAttrs),
            ));
  }
}
