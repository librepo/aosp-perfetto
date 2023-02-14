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

export interface ButtonAttrs {
  // Optional text to display on the button.
  label?: string;
  // Optional material icon to display on the left hand side of the text.
  icon?: string;
  // Always show the button in its "active" state. Defaults to false.
  active?: boolean;
  // Click handler.
  onclick?: (e: Event) => void;
  // Remaining attributes forwarded to the underlying HTML button.
  [htmlAttrs: string]: any;
}

// A button component, featuring a label and optional icon.
export class Button implements m.ClassComponent<ButtonAttrs> {
  view({attrs}: m.CVnode<ButtonAttrs>) {
    const {label, icon, active = false, ...htmlAttrs} = attrs;

    const activeClass = active ? '.perfetto-active' : '';

    if (icon) {
      return m(
          'button.perfetto-button' + activeClass,
          {...htmlAttrs},
          this.renderIcon(attrs),
          this.renderLabel(attrs),
      );
    } else {
      return m('button.perfetto-button' + activeClass, {...htmlAttrs}, label);
    }
  }

  renderLabel(attrs: ButtonAttrs) {
    const {label} = attrs;
    if (label) {
      return m('span', label);
    } else {
      return null;
    }
  }

  renderIcon(attrs: ButtonAttrs) {
    const {icon} = attrs;
    if (icon) {
      return m('i.material-icons', icon);
    } else {
      return null;
    }
  }
}
