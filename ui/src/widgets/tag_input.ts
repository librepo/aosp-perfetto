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

import m from 'mithril';

import {HTMLAttrs} from './common';
import {Icon} from './icon';

export interface TagInputAttrs extends HTMLAttrs {
  value?: string;
  onChange?: (text: string) => void;
  tags?: string[];
  onTagAdd?: (text: string) => void;
  onTagRemove?: (index: number) => void;
}

export class TagInput implements m.ClassComponent<TagInputAttrs> {
  view({attrs}: m.CVnode<TagInputAttrs>) {
    const {
      value,
      onChange = () => {},
      tags = [],
      onTagAdd = () => {},
      onTagRemove = () => {},
      ...htmlAttrs
    } = attrs;

    return m(
      '.pf-tag-input',
      htmlAttrs,
      tags.map((tag, index) => renderTag(tag, () => onTagRemove(index))),
      m('input', {
        onkeydown: (ev: KeyboardEvent) => {
          if (ev.key === 'Enter') {
            const el = ev.target as HTMLInputElement;
            onTagAdd(el.value);
          }
        },
        value,
        oninput: (ev: InputEvent) => {
          const el = ev.target as HTMLInputElement;
          onChange(el.value);
        },
      }),
    );
  }
}

function renderTag(text: string, onRemove: () => void): m.Children {
  return m(
    'span.pf-tag',
    text,
    m(Icon, {
      icon: 'close',
      onclick: () => {
        onRemove();
      },
    }),
  );
}
