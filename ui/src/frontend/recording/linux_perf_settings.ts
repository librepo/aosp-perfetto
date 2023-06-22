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

import {produce} from 'immer';
import m from 'mithril';

import {Actions} from '../../common/actions';
import {globals} from '../globals';
import {
  CategoryGetter,
  Probe,
  ProbeAttrs,
  Slider,
  SliderAttrs,
} from '../record_widgets';
import {TextArea} from '../widgets/text_area';

import {RecordingSectionAttrs} from './recording_sections';

export interface LinuxPerfConfiguration {
  targets: string[];
}

export class LinuxPerfSettings implements
    m.ClassComponent<RecordingSectionAttrs> {
  config = {targets: []} as LinuxPerfConfiguration;
  view({attrs}: m.CVnode<RecordingSectionAttrs>) {
    const commandLineGetter: CategoryGetter = {
      get: (cfg) => cfg.targetCmdLine,
      set: (cfg, val) => cfg.targetCmdLine = val,
    };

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
              unit: '/sec',
              set: (cfg, val) => cfg.samplingFrequency = val,
              get: (cfg) => cfg.samplingFrequency,
            } as SliderAttrs),
            m(TextArea, {
              oninput: (event: Event) => {
                const eventTarget = event.target as HTMLTextAreaElement;
                const data = eventTarget.value;
                this.config.targets = data.split(',');
                const traceCfg =
                    produce(globals.state.recordConfig, (draft) => {
                      commandLineGetter.set(draft, this.config.targets);
                    });
                globals.dispatch(Actions.setRecordConfig({config: traceCfg}));
                globals.rafScheduler.scheduleFullRedraw();
              },
              value: this.config?.targets.toString(),
              placeholder:
                  'Target Commandline options: enter text as a comma-separated list',
              extraClasses: ['.pf-text-input-large'],
            }),

            ));
  }
}
