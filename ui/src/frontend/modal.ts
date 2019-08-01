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

// We need any here so we can accept vnodes with arbitrary attrs.
// tslint:disable-next-line:no-any
export type AnyAttrsVnode = m.Vnode<any, {}>;

interface ModalDefinition {
  title: string;
  content: AnyAttrsVnode;
  buttons: Button[];
}

export interface Button {
  text: string;
  primary: boolean;
  id: string;
}

export class Modal {
  idClicked = '';

  async showModal(attrs: ModalDefinition): Promise<string> {
    const modal = document.querySelector('.modal') as HTMLElement;
    m.render(
        modal,
        m('div',
          {tabindex: -1, class: 'modal-overlay', 'data-micromodal-close': true},
          m('div',
            {
              role: 'dialog',
              'aria-model': 'true',
              'aria-labelledby': 'modal-1-title',
              class: 'modal-container'
            },
            m('header',
              {class: 'modal-header'},
              m('h2#modal-1-title', {class: 'modal-title'}, attrs.title),
              m('button', {
                'aria-label': 'Close Modal',
                class: 'modal-close',
                'data-micromodal-close': true
              })),
            m('main#modal-1-content', {class: 'modal-content'}, attrs.content),
            m('footer',
              {class: 'modal-footer'},
              ...this.makeButtons(attrs.buttons)))));
    return new Promise((resolve) => {
      MicroModal.show('main-modal', {
        onClose: () => {
          resolve(this.idClicked);
        },
        awaitCloseAnimation: true
      });
    });
  }

  makeButtons(buttonDefinition: Button[]): Array<m.Vnode<Button>> {
    const buttons: Array<m.Vnode<Button>> = [];
    buttonDefinition.forEach(button => {
      const classValue =
          button.primary ? 'modal-btn modal-btn-primary' : 'modal-btn';
      buttons.push(
          m('button',
            {
              class: classValue,
              id: button.id,
              'data-micromodal-close': true,
              onclick: () => {
                this.idClicked = button.id;
              }
            },
            button.text));
    });
    return buttons;
  }
}