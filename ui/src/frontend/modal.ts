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

import * as m from 'mithril';
import {defer, Deferred} from '../base/deferred';
import {assertTrue} from '../base/logging';
import {globals} from './globals';

// We need any here so we can accept vnodes with arbitrary attrs.
// tslint:disable-next-line:no-any
export type AnyAttrsVnode = m.Vnode<any, {}>;

export interface ModalDefinition {
  title: string;
  content: AnyAttrsVnode;
  buttons ?: Button[];
  onClose ?: Deferred<void>;
}

export interface Button {
  text: string;
  primary: boolean;
  id: string;
  action: () => void;
}

function makeButtons(buttonDefinition?: Button[], closeDialog ?: () => void) {
  const buttons: Array<m.Vnode<Button>> = [];
  (buttonDefinition || []).forEach((button) => {
    buttons.push(
        m('button[data-micromodal-close].modal-btn',
            {
              class: button.primary ? 'modal-btn-primary' : '',
              id: button.id,
              onclick: () => {
                button.action();
                if (closeDialog !== undefined) closeDialog();
              },
            },
            button.text));
  });
  return buttons;
}

export function showPartialModal(attrs: ModalDefinition): m.Vnode {
  return m(
    '.partial-modal-overlay',
    { tabindex: -1 },
    m('.partial-modal-container',
      m('header.partial-modal-header', m('h2.modal-title', attrs.title)),
      m('main.modal-content', attrs.content),
      m('footer.modal-footer', ...makeButtons(attrs.buttons))));
}


// ///////////////////////////////////////////////////////////////////////////

let curModalAttrs : ModalDefinition | undefined = undefined;
let curModalGeneration = 0;

// This component is referenced from pages.ts and renders the current modal
// dialog (if any).
export class CurrentModalDialog implements m.ClassComponent {
  view() {
    if (curModalAttrs === undefined) return null;
    // Here we return an array so that Mithril's diff engine destroys and
    // recreates the component every time the generation (which becomes the
    // Mithril's component key) changes. `key` works only when returning arrays.
    return [m(Modal, {...curModalAttrs, key: curModalGeneration})];
  }
}


export async function showModal(attrs: ModalDefinition): Promise<void> {
  // When using showModal, the caller cannot pass an onClose promise. It should
  // use the returned promised instead. onClose is only for clients using the
  // Mithril component directly.
  assertTrue(attrs.onClose === undefined);

  const promise = defer<void>();
  curModalAttrs = {...attrs, onClose: promise} as ModalDefinition;
  curModalGeneration++;
  console.log('showModal', curModalGeneration);  // DNS
  globals.rafScheduler.scheduleFullRedraw();
  return promise;
}


export class Modal implements m.ClassComponent<ModalDefinition> {
  private closed = false;
  private closePromiseResolved = false;

  view(vnode: m.Vnode<ModalDefinition>) {
    if (this.closed) {
      if (!this.closePromiseResolved) {
        console.log('resolving close', !!vnode.attrs.onClose);  // DNS
        this.closePromiseResolved = true;
        curModalAttrs = undefined;
        if (vnode.attrs.onClose !== undefined) {
          vnode.attrs.onClose.resolve();
        }
        // TODO await animation.
      }
      return null;
    }

    const attrs = vnode.attrs;
    return m('.modal2-backdrop',
        {
          onclick: this.onclick.bind(this),
          onkeyup: this.onkeyupdown.bind(this),
          onkeydown: this.onkeyupdown.bind(this),
          tabIndex: 0,
        },
        m(
            '.modal2 .modal-container[aria-labelledby=mm-title][aria-model][role=dialog]',
            m('header.modal-header',
                m('h2.modal-title', {id: 'mm-title'}, attrs.title),
                m('button.modal-close[aria-label=Close Modal]',
                    {onclick: () => this.close()}),
            ),
            m('main.modal-content', attrs.content),
            m('footer.modal-footer',
                ...makeButtons(attrs.buttons, () => this.close()),
            ),
        ));
  }

  oncreate(vnode: m.VnodeDOM<ModalDefinition>) {
    if (vnode.dom instanceof HTMLElement) {
      // This is to react to Escape keydown even if the user has not clicked on
      // any element in the modal dialog.
      vnode.dom.focus();
    }
  }

  onclick(e: MouseEvent) {
    e.stopPropagation();
    const t = e.target;
    // Only react when clicking on the backdrop. Don't close if the user clicks
    // on the dialog itself.
    if (t instanceof Element && t.classList.contains('modal2-backdrop')) {
      this.close();
    }
  }

  onkeyupdown(e: KeyboardEvent) {
    e.stopPropagation();
    if (e.key === 'Escape' && e.type !== 'keyup') this.close();
    // if (e.key === 'Tab') e.preventDefault();
  }

  close() {
    this.closed = true;
    globals.rafScheduler.scheduleFullRedraw();
  }
}
