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

import * as m from 'mithril';

import {EngineProxy} from '../../common/engine';
import {Button} from '../../frontend/widgets/button';
import {Select} from '../../frontend/widgets/select';
import {TextInput} from '../../frontend/widgets/text_input';
import {Tree, TreeNode} from '../../frontend/widgets/tree';
import {addDebugTrack} from './slice_track';

export const ARG_PREFIX = 'arg_';
const INPUT_FIELD_ID = 'add_debug_track_menu_name';

export function uuidToViewName(uuid: string): string {
  return `view_${uuid.split('-').join('_')}`;
}

interface AddDebugTrackMenuAttrs {
  sqlViewName: string;
  columns: string[];
  engine: EngineProxy;
}

export class AddDebugTrackMenu implements
    m.ClassComponent<AddDebugTrackMenuAttrs> {
  view(vnode: m.Vnode<AddDebugTrackMenuAttrs>) {
    const optionId = (name: string) => `add_debug_track_menu_option_${name}`;
    const chooseDefaultOption = (name: string) => {
      for (const column of vnode.attrs.columns) {
        if (column === name) return column;
      }
      for (const column of vnode.attrs.columns) {
        if (column.endsWith(`_${name}`)) return column;
      }
      return undefined;
    };
    const renderSelect = (name: string) => {
      const defaultOption = chooseDefaultOption(name);
      const options = [];
      for (const column of vnode.attrs.columns) {
        options.push(
            m('option',
              {selected: defaultOption === column ? true : undefined},
              column));
      }
      return m(TreeNode, {
        left: name,
        right: m(Select, {id: optionId(name)}, options),
      });
    };
    const getSelectValue = (name: string) =>
        (document.getElementById(optionId(name)) as HTMLSelectElement).value;
    return [
      m(
          Tree,
          m(TreeNode, {
            left: 'Name',
            right: m(TextInput, {
              id: INPUT_FIELD_ID,
              onkeydown: (e: KeyboardEvent) => {
                // Allow Esc to close popup.
                if (e.key === 'Escape') return;
                e.stopPropagation();
              },
            }),
          }),
          renderSelect('ts'),
          renderSelect('dur'),
          renderSelect('name'),
          ),
      m(Button, {
        label: 'Show',
        onclick: () => {
          const name =
              (document.getElementById(INPUT_FIELD_ID) as HTMLInputElement)
                  .value;
          addDebugTrack(
              vnode.attrs.engine,
              vnode.attrs.sqlViewName,
              name,
              {
                ts: getSelectValue('ts'),
                dur: getSelectValue('dur'),
                name: getSelectValue('name'),
              },
              vnode.attrs.columns);
        },
      }),
    ];
  }
}
