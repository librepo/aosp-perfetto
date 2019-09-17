// Copyright (C) 2019 The Android Open Source Project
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

import * as MicroModal from 'micromodal';
import * as m from 'mithril';

import {AnyAttrsVnode} from './modal';

let modalOpened = false;
export function showRecordModal(pages: AnyAttrsVnode) {
  const modal = document.querySelector('#record-modal');
  console.assert(modal);
  if (!modal) return;
  m.render(
      modal,
      m('.modal-overlay',
        {tabindex: -1},
        m('.modal-container[aria-labelledby=mm-title][aria-model][role=dialog]',
          m('main.modal-content', pages))));
  modalOpened = true;
  MicroModal.show('record-modal', {onClose: () => modalOpened = false});
}

export function hideRecordModal() {
  if (modalOpened) MicroModal.close();
}
