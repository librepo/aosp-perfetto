// Copyright (C) 2022 The Android Open Source Project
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

let visibleModalsCount = 0;

export class ModalComponent implements m.ClassComponent {
  view(vnode: m.Vnode): m.Child {
    return m('div.modal-backdrop', m('div.modal-content', vnode.children));
  }

  oncreate() {
    if (visibleModalsCount > 0) {
      console.error('More than one modal visible at a time!');
    }

    visibleModalsCount++;
  }

  onremove() {
    visibleModalsCount--;
  }
}
