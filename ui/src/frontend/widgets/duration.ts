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

import {copyToClipboard} from '../../base/clipboard';
import {Icons} from '../../base/semantic_icons';
import {Duration, duration} from '../../base/time';
import {
  DurationFormat,
  durationFormat,
  setDurationFormat,
} from '../../common/timestamp_format';
import {raf} from '../../core/raf_scheduler';
import {Anchor} from '../../widgets/anchor';
import {MenuDivider, MenuItem, PopupMenu2} from '../../widgets/menu';

interface DurationWidgetAttrs {
  dur: duration;
  extraMenuItems?: m.Child[];
}

export class DurationWidget implements m.ClassComponent<DurationWidgetAttrs> {
  view({attrs}: m.Vnode<DurationWidgetAttrs>) {
    const {dur} = attrs;
    return m(
        PopupMenu2,
        {
          trigger: m(Anchor, renderDuration(dur)),
        },
        m(MenuItem, {
          icon: Icons.Copy,
          label: `Copy raw value`,
          onclick: () => {
            copyToClipboard(dur.toString());
          },
        }),
        m(
            MenuItem,
            {
              icon: Icons.FormatOptions,
              label: 'Duration format',
            },
            menuItemForFormat(DurationFormat.Full, 'Full'),
            menuItemForFormat(DurationFormat.HumanReadable, 'Human readable'),
            menuItemForFormat(DurationFormat.Seconds, 'Seconds'),
            menuItemForFormat(DurationFormat.Raw, 'Raw'),
            menuItemForFormat(
                DurationFormat.RawLocale,
                'Raw (with locale-specific formatting)'),
            ),
        attrs.extraMenuItems ? [m(MenuDivider), attrs.extraMenuItems] : null,
    );
  }
}

function menuItemForFormat(value: DurationFormat, label: string): m.Children {
  return m(MenuItem, {
    label,
    active: value === durationFormat(),
    onclick: () => {
      setDurationFormat(value);
      raf.scheduleFullRedraw();
    },
  });
}


export function renderDuration(dur: duration): string {
  const fmt = durationFormat();
  switch (fmt) {
    case DurationFormat.Full:
      return Duration.format(dur);
    case DurationFormat.HumanReadable:
      return Duration.humanise(dur);
    case DurationFormat.Raw:
      return dur.toString();
    case DurationFormat.RawLocale:
      return dur.toLocaleString();
    case DurationFormat.Seconds:
      return Duration.formatSeconds(dur);
    default:
      const x: never = fmt;
      throw new Error(`Invalid format ${x}`);
  }
}
