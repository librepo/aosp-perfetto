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

import {formatTimestampRaw, SPACE} from '../../common/time';
// import {Anchor} from '../anchor';
import {copyToClipboard} from '../clipboard';
import {Icons} from '../semantic_icons';
import {TPTimestamp} from '../sql_types';
import {Button} from './button';
import {MenuItem, PopupMenu2} from './menu';

// import {MenuItem, PopupMenu2} from './menu';

interface TimestampAttrs {
  // The timestamp to print, this should be the absolute, raw timestamp as
  // found in trace processor.
  ts: TPTimestamp;
  units?: boolean;
}

export class Timestamp implements m.ClassComponent<TimestampAttrs> {
  view({attrs}: m.Vnode<TimestampAttrs>) {
    const {ts} = attrs;
    const [first, second] = formatTimestampRaw(ts);
    if (second) {
      const [mm, uu, nn] = second.split(SPACE);
      return [
        m(
            'span.pf-time',
            m('span.pf-time-hms', first),
            '.',
            m('span.pf-time-millis', mm),
            m('span.pf-time-micros', uu),
            m('span.pf-time-nanos', nn),
            ),
        m(
            PopupMenu2,
            {
              trigger:
                  m(Button,
                    {icon: Icons.ContextMenu, compact: true, minimal: true}),

            },
            m(MenuItem, {
              icon: Icons.Copy,
              label: `Copy raw value`,
              onclick: () => {
                copyToClipboard(ts.toString());
              },
            }),
            ),
      ];
    } else {
      return null;
    }
  }
}
