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

import {z} from 'zod';
import m from 'mithril';
import {ProbeSetting} from '../config_interfaces';
import {assertTrue} from '../../../../base/logging';

export interface SliderAttrs {
  title: string;
  values: number[];
  default?: number;
  icon?: string;
  cssClass?: string;
  isTime?: boolean;
  unit: string;
  min?: number;
  description?: string;
  disabled?: boolean;
  zeroIsDefault?: boolean;
}

// default({}) ensures at compile-time that every entry is either optional
// or has a default value.
const SCHEMA = z.object({value: z.number().optional()}).default({});
type State = z.infer<typeof SCHEMA>;

export function slider(id: string, attrs: SliderAttrs): ProbeSetting {
  assertTrue(
    attrs.default === undefined || attrs.values.includes(attrs.default),
  );
  return {
    id,
    schema: SCHEMA,
    render: (probeState: object) =>
      m(SliderRenderer, {...attrs, probeState: probeState as State}),
  };
}

export function pollIntervalSlider(id: string, attrs?: Partial<SliderAttrs>) {
  const values = attrs?.values ?? [250, 500, 1000, 2500, 5000, 30000, 60000];
  return slider(id, {
    title: 'Poll interval',
    values,
    cssClass: '.thin',
    unit: 'ms',
    min: values[0],
    ...attrs,
  });
}

interface SliderCompAttrs extends SliderAttrs {
  probeState: State;
}

class SliderRenderer implements m.ClassComponent<SliderCompAttrs> {
  private onValueChange(attrs: SliderCompAttrs, newVal: number) {
    attrs.probeState.value = newVal;
    // m.redraw();
  }

  onTimeValueChange(attrs: SliderCompAttrs, hms: string) {
    try {
      const date = new Date(`1970-01-01T${hms}.000Z`);
      if (isNaN(date.getTime())) return;
      this.onValueChange(attrs, date.getTime());
    } catch {}
  }

  onSliderChange(attrs: SliderCompAttrs, newIdx: number) {
    this.onValueChange(attrs, attrs.values[newIdx]);
  }

  view({attrs, children}: m.CVnode<SliderCompAttrs>) {
    const id = attrs.title.replace(/[^a-z0-9]/gim, '_').toLowerCase();
    const maxIdx = attrs.values.length - 1;
    const val = attrs.probeState.value ?? attrs.default ?? attrs.values[0];
    let min = attrs.min ?? 1;
    if (attrs.zeroIsDefault) {
      min = Math.min(0, min);
    }
    const description = attrs.description;
    const disabled = attrs.disabled;

    // Find the index of the closest value in the slider.
    let idx = 0;
    for (; idx < attrs.values.length && attrs.values[idx] < val; idx++) {}

    let spinnerCfg = {};
    if (attrs.isTime) {
      spinnerCfg = {
        type: 'text',
        pattern: '(0[0-9]|1[0-9]|2[0-3])(:[0-5][0-9]){2}', // hh:mm:ss
        value: new Date(val).toISOString().substr(11, 8),
        oninput: (e: InputEvent) => {
          this.onTimeValueChange(attrs, (e.target as HTMLInputElement).value);
        },
      };
    } else {
      const isDefault = attrs.zeroIsDefault && val === 0;
      spinnerCfg = {
        type: 'number',
        value: isDefault ? '' : val,
        placeholder: isDefault ? '(default)' : '',
        oninput: (e: InputEvent) => {
          this.onValueChange(attrs, +(e.target as HTMLInputElement).value);
        },
      };
    }
    return m(
      '.slider' + (attrs.cssClass ?? ''),
      m('header', attrs.title),
      description ? m('header.descr', attrs.description, children) : '',
      attrs.icon !== undefined ? m('i.material-icons', attrs.icon) : [],
      m(`input[id="${id}"][type=range][min=0][max=${maxIdx}][value=${idx}]`, {
        disabled,
        oninput: (e: InputEvent) => {
          this.onSliderChange(attrs, +(e.target as HTMLInputElement).value);
        },
      }),
      m(`input.spinner[min=${min}][for=${id}]`, spinnerCfg),
      m('.unit', attrs.unit),
    );
  }
}
