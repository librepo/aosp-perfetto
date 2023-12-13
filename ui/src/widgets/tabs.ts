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

import {classNames} from '../base/classnames';

import {Icon} from './icon';

export interface TabAttrs {
  // Text to display on the tab button.
  label: string;
  // Optional left icon.
  icon?: string;
  // Optional right icon.
  rightIcon?: string;
  // Make the item appear greyed out block any interaction with it. No events
  // will be fired.
  // Defaults to false.
  disabled?: boolean;
  // Show the tab as if the "active" pseudo class were applied, which
  // makes the button look permanently pressed.
  // Defaults to false.
  active?: boolean;
  // Remaining attributes forwarded to the underlying HTML element.
  [htmlAttrs: string]: any;
}

export class Tab implements m.ClassComponent<TabAttrs> {
  view({attrs}: m.CVnode<TabAttrs>) {
    const {label, icon, rightIcon, disabled, active, ...htmlAttrs} = attrs;

    const classes = classNames(active && 'pf-active');

    return m(
        'button.pf-tab' + (disabled ? '[disabled]' : ''),
        {class: classes, ...htmlAttrs},
        icon && m(Icon, {className: 'pf-left-icon', icon}),
        rightIcon && m(Icon, {className: 'pf-right-icon', icon: rightIcon}),
        label);
  }
};

// A simple container for a tabed nav.
// The tab contents are passed in as children, and are typically Tabs
// but may be any mithril component.
export class TabNav implements m.ClassComponent {
  view({children}: m.CVnode) {
    return m('.pf-tab-nav', children);
  }
};
