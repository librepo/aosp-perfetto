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
  Getter,
  Probe,
  ProbeAttrs,
  Setter,
  Slider,
  SliderAttrs,
} from '../record_widgets';
import {FilterableSelect} from '../widgets/select';
import {TextArea} from '../widgets/text_area';

import {RecordingSectionAttrs} from './recording_sections';

export interface LinuxPerfConfiguration {
  targets: string[];
}

interface StringGetter {
  get: Getter<string>;
  set: Setter<string>;
}

export class LinuxPerfSettings implements
    m.ClassComponent<RecordingSectionAttrs> {
  config = {targets: []} as LinuxPerfConfiguration;
  view({attrs}: m.CVnode<RecordingSectionAttrs>) {
    const commandLineGetter: CategoryGetter = {
      get: (cfg) => cfg.targetCmdLine,
      set: (cfg, val) => cfg.targetCmdLine = val,
    };

    const counterGetter: StringGetter = {
      get: (cfg) => cfg.timebaseCounter,
      set: (cfg, val) => cfg.timebaseCounter = val,
    };

    return m(
        `.record-section${attrs.cssClass}`,
        m(Probe,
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
          m(TextArea, {
            oninput: (event: Event) => {
              const eventTarget = event.target as HTMLTextAreaElement;
              const data = eventTarget.value;
              this.config.targets = data.split(',');
              const traceCfg = produce(globals.state.recordConfig, (draft) => {
                commandLineGetter.set(draft, this.config.targets);
              });
              globals.dispatch(Actions.setRecordConfig({config: traceCfg}));
              globals.rafScheduler.scheduleFullRedraw();
            },
            value: this.config?.targets.toString(),
            placeholder:
                'Target Commandline options: enter text as a comma-separated ' +
                'list',
            extraClasses: ['.pf-text-input-large'],
          }),
          m(FilterableSelect, {
            values: [
              'UNKNOWN_COUNTER',
              'SW_CPU_CLOCK',
              'SW_PAGE_FAULTS',
              'SW_TASK_CLOCK',
              'SW_CONTEXT_SWITCHES',
              'SW_CPU_MIGRATIONS',
              'SW_PAGE_FAULTS_MIN',
              'SW_PAGE_FAULTS_MAJ',
              'SW_ALIGNMENT_FAULTS',
              'SW_EMULATION_FAULTS',
              'SW_DUMMY',
              'HW_CPU_CYCLES',
              'HW_INSTRUCTIONS',
              'HW_CACHE_REFERENCES',
              'HW_CACHE_MISSES',
              'HW_BRANCH_INSTRUCTIONS',
              'HW_BRANCH_MISSES',
              'HW_BUS_CYCLES',
              'HW_STALLED_CYCLES_FRONTEND',
              'HW_STALLED_CYCLES_BACKEND',
              'HW_REF_CPU_CYCLES',
            ],
            onSelected: (selection: string) => {
              console.log(selection);
              const traceCfg = produce(globals.state.recordConfig, (draft) => {
                counterGetter.set(draft, selection);
              });
              globals.dispatch(Actions.setRecordConfig({config: traceCfg}));
              globals.rafScheduler.scheduleFullRedraw();
            },
          })));
  }
}
