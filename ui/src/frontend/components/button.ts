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
const classNames = require('classnames');

interface CommonAttrs {
  // Always show the button as if the "active" pseudo class were applied, which
  // makes it look as though the button were constantly being pressed/clicked.
  // Useful when using the button to toggle some state.
  // Defaults to false.
  active?: boolean;
  // Use minimal padding on the horizontal axis of the button.
  // Defaults to false.
  compact?: boolean;
  // Reduces border and button decorations.
  // Defaults to false.
  minimal?: boolean;
  // A disabled button is greyed out and cannot be interactived with. No events
  // will be fired.
  // Defaults to false.
  disabled?: boolean;
  // Remaining attributes forwarded to the underlying HTML button.
  [htmlAttrs: string]: any;
}

interface IconButtonAttrs extends CommonAttrs {
  // Icon buttons require an icon.
  icon: string;
}

interface LabelButtonAttrs extends CommonAttrs {
  // Label buttons require a label.
  label: string;
  // Label buttons can have an optional icon.
  icon?: string;
}

export type ButtonAttrs = LabelButtonAttrs|IconButtonAttrs;

// A button component, featuring a label and optional icon.
export class Button implements m.ClassComponent<ButtonAttrs> {
  view({attrs}: m.CVnode<ButtonAttrs>) {
    const {
      label,
      icon,
      active = false,
      compact = false,
      minimal = false,
      disabled = false,
      ...htmlAttrs
    } = attrs;

    const classes = classNames(
        'perfetto-button',
        'perfetto-control',
        active && 'perfetto-active',
        compact && 'perfetto-compact',
        minimal && 'perfetto-minimal',
        (icon && !label) && 'perfetto-icon-only',
    );

    return m(
        'button' + (disabled ? '[disabled]' : ''),
        {
          class: classes,
          ...htmlAttrs,
        },
        icon && m('i', icon),
        label || '\u200B',  // Zero width space keeps button in-flow
    );
  }
}
