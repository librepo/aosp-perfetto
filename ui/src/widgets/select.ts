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

import {exists} from '../base/utils';

import {HTMLInputAttrs} from './common';
import {Menu, MenuItem} from './menu';
import {scheduleFullRedraw} from './raf';
import {TextInput} from './text_input';
import {hasModKey, modKey} from '../base/hotkeys';
import {uuidv4} from '../base/uuid';

export class Select implements m.ClassComponent<HTMLInputAttrs> {
  view({attrs, children}: m.CVnode<HTMLInputAttrs>) {
    return m('select.pf-select', attrs, children);
  }
}

export interface FilterableSelectAttrs {
  // Whether to show a search box. Defaults to false.
  filterable?: boolean;
  // The values to show in the select.
  values: string[];
  // Called when the user selects an option.
  onSelected: (value: string) => void;
  // If set, only the first maxDisplayedItems will be shown.
  maxDisplayedItems?: number;
  // Whether the input field should be focused when the widget is created.
  autofocusInput?: boolean;
  // Whether multiple items can be selected at once through control-click.
  allowsMultipleSelection?: boolean;
}

// A select widget with a search box, allowing the user to filter the options.
export class FilterableSelect
  implements m.ClassComponent<FilterableSelectAttrs>
{
  searchText = '';
  // The list of values that have already been selected (for cases when Control-Click is used to select multiple rows).
  ignoredValues: Set<string> = new Set();

  view({attrs}: m.CVnode<FilterableSelectAttrs>) {
    const filteredValues = attrs.values
      .filter((name) => !this.ignoredValues.has(name))
      .filter((name) => {
        return name.toLowerCase().includes(this.searchText.toLowerCase());
      });

    const displayedValues =
      attrs.maxDisplayedItems === undefined
        ? filteredValues
        : filteredValues.slice(0, attrs.maxDisplayedItems);

    const extraItems =
      exists(attrs.maxDisplayedItems) &&
      Math.max(0, filteredValues.length - attrs.maxDisplayedItems);

    const uuid = uuidv4();

    // TODO(altimin): when the user presses enter and there is only one item,
    // select the first one.
    // MAYBE(altimin): when the user presses enter and there are multiple items,
    // select the first one.
    return m(
      'div',
      m(
        '.pf-search-bar',
        m(TextInput, {
          autofocus: true,
          oninput: (event: Event) => {
            const eventTarget = event.target as HTMLTextAreaElement;
            this.searchText = eventTarget.value;
            scheduleFullRedraw();
          },
          onkeydown: (event: KeyboardEvent) => {
            if (filteredValues.length === 0) return;
            if (event.key === 'Enter') {
              // If there is only one item or Mod-Enter was pressed, select the first element.
              if (filteredValues.length === 1 || hasModKey(event)) {
                const params = {bubbles: true};
                if (hasModKey(event)) {
                  Object.assign(params, modKey());
                }
                const pointerEvent = new PointerEvent('click', params);
                (
                  document.getElementById(uuid)
                    ?.children[0] as HTMLElement | null
                )?.dispatchEvent(pointerEvent);
              }
            }
          },
          onload: (event: Event) => {
            if (!attrs.autofocusInput) return;
            const eventTarget = event.target as HTMLTextAreaElement;
            eventTarget.focus();
          },
          value: this.searchText,
          placeholder: 'Filter...',
          className: 'pf-search-box',
        }),
      ),
      m(
        Menu,
        {
          id: uuid,
        },
        ...displayedValues.map((value) =>
          m(MenuItem, {
            label: value,
            onclick: (e: Event) => {
              attrs.onSelected(value);
              // For Control-Click, we don't want to close the menu to allow the user to select multiple items in one go.
              if (
                attrs.allowsMultipleSelection === true &&
                e instanceof PointerEvent &&
                hasModKey(e)
              ) {
                // Hide the item from the list.
                this.ignoredValues.add(value);
                e.stopPropagation();
                scheduleFullRedraw();
              }
              // Otherwise this popup will be closed.
            },
          }),
        ),
        Boolean(extraItems) && m('i', `+${extraItems} more`),
      ),
    );
  }
}
