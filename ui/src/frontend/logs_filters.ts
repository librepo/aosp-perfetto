// Copyright (C) 2019 The Android Open Source Project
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

import * as m from 'mithril';

import {Actions} from '../common/actions';

import {globals} from './globals';

export const LOG_PRIORITIES = ['-', '-', 'V', 'D', 'I', 'W', 'E', 'F'];
const IGNORED_STATES = 2;

interface PriorityWidgetAttrs {
  options: string[];
  selectedIndex: number;
  onSelect: (id: number) => void;
}

class PriorityWidget implements m.ClassComponent<PriorityWidgetAttrs> {
  view(vnode: m.Vnode<PriorityWidgetAttrs>) {
    const attrs = vnode.attrs;
    const optionComponents = [];
    for (let i = IGNORED_STATES; i < attrs.options.length; i++) {
      const selected = i === attrs.selectedIndex;
      optionComponents.push(
          m('option', {value: i, selected}, attrs.options[i]));
    }
    return m(
        'select',
        {
          onchange: (e: InputEvent) => {
            const value = (e.target as HTMLSelectElement).value;
            console.log('selected value: ' + Number(value));
            attrs.onSelect(Number(value));
          },
        },
        optionComponents,
    );
  }
}

export class LogsFilters implements m.ClassComponent {
  private selectedIndex = 0;

  view(_: m.CVnode<{}>) {
    return m('.log-filters', m('.log-label', 'Log Level'), m(PriorityWidget, {
               options: LOG_PRIORITIES,
               selectedIndex: this.selectedIndex,
               onSelect: (newSelectionIndex) => {
                 this.selectedIndex = newSelectionIndex;
                 globals.dispatch(
                     Actions.setLogLevel({logLevel: newSelectionIndex}));
                 // globals.rafScheduler.scheduleFullRedraw();
               },
             }));
  }
}
