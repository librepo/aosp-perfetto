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

import {Anchor} from '../anchor';
import {copyToClipboard} from '../clipboard';

import {MenuItem, PopupMenu2} from './menu';

type SQLID = number;

export interface SqlRefAttrs {
  // Optional text to show to the right of the checkbox.
  table: string;
  // Whether the label is checked or not, defaults to false.
  // If omitted, the checkbox will be uncontrolled.
  id?: SQLID;
}

export class SqlRef implements m.ClassComponent<SqlRefAttrs> {
  view({attrs}: m.CVnode<SqlRefAttrs>) {
    const {table, id} = attrs;

    // The default checkbox is removed and an entirely new one created inside
    // the span element in CSS.
    if (id !== undefined) {
      return m(
          PopupMenu2,
          {
            trigger: m(Anchor, {
              text: `${table}[${id}]`,
            }),
          },
          m(MenuItem, {
            label: 'Copy ID',
            icon: 'content_copy',
            onclick: () => copyToClipboard(`${id}`),
          }),
          m(MenuItem, {
            label: 'Copy SQL query',
            icon: 'file_copy',
            onclick: () =>
                copyToClipboard(`select * from ${table} where id=${id}`),
          }),
      );
    } else {
      return `${table}[Unknown]`;
    }
  }
}
