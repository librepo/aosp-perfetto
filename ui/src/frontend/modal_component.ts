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

interface ModalComponentAttrs {
  title: string;
  onDismissed?: () => void;
}

export class ModalComponent implements m.ClassComponent<ModalComponentAttrs> {
  static visibleModalsCount = 0;

  view(vnode: m.Vnode<ModalComponentAttrs>): m.Child {
    return m(
        '.modal-overlay',
        m('.modal-container',
          m('.modal-header',
            m('h2.modal-title', vnode.attrs.title),
            m('button.modal-close', {
              onclick() {
                if (vnode.attrs.onDismissed !== undefined) {
                  vnode.attrs.onDismissed();
                }
              }
            })),
          vnode.children));
  }

  oncreate() {
    if (ModalComponent.visibleModalsCount > 0) {
      throw new Error('More than one modal visible at a time!');
    }

    ModalComponent.visibleModalsCount++;
  }

  onremove() {
    ModalComponent.visibleModalsCount--;
  }
}
