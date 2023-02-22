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
import {Button} from './button';

export class WidgetGallery implements m.ClassComponent {
  view(): m.Child {
    return m(
        '.widget-gallery',
        m('h2', 'Buttons'),
        m(Button, {
          label: 'Button with label',
        }),
        m('br'),
        m(Button, {
          icon: 'more_horiz',
          onclick: () => {
            alert('This is an example of button with icon');
          },
        }),
        m('br'),
        m(Button, {
          label: 'Button with label and icon',
          icon: 'menu',
        }),
    );
  }
}
