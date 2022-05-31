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


// This module deals with modal dialogs. Unlike most components, here we want to
// render the DOM elements outside of the corresponding vdom tree. For instance
// we might want to instantiate a modal dialog all the way down from a nested
// Mithril sub-component, but we want the result dom element to be nested under
// the root <body>.
//
// This is achieved by splitting:
// 1. ModalContainer: it's the placeholder (e.g., the thing that should be added
//    under <body>) where the DOM elements will be rendered into. This is NOT
//    a mithril component itself.
// 2. ModalDialog: is the Mithril component with the actual VDOM->DOM handling.
//    This can be used directly in the cases where the modal DOM should be
//    placed presicely where the corresponding Mithril VDOM is.

// Usage (in the case of DOM not matching VDOM):
// - Create a ModalContainer instance somewhere (e.g. a singleton for the case
//   of the full-screen modal dialog).
// - In the view() method of the component that should host the DOM elements
//   (e.g. in the root pages.ts) do the following:
//   view() {
//     return m('main',
//        m('h2', ...)
//        modalContainerInstance.render();
//   }
//
// - In the view() method of the nested component that wants to show the modal
//   dialog do the following:
//   view() {
//     if (shouldShowModalDialog) {
//       modalContainerInstance.update({title: 'Foo', content, buttons: ...});
//     }
//     return m('.nested-widget',
//       m('div', ...));
//   }
//
// For one-show use-cases it's still possible to just use:
// showModal({title: 'Foo', content, buttons: ...});

import * as m from 'mithril';
import {defer} from '../base/deferred';
import {assertTrue} from '../base/logging';
import {globals} from './globals';

// We need any here so we can accept vnodes with arbitrary attrs.
// tslint:disable-next-line:no-any
type AnyAttrsVnode = m.Vnode<any, {}>;

export interface ModalDefinition {
  title: string;
  content: AnyAttrsVnode;
  vAlign?: 'MIDDLE' /* default */|'TOP';
  buttons?: Button[];
  onClose?: () => void;
}

export interface Button {
  text: string;
  primary?: boolean;
  id?: string;
  action?: () => void;
}


// The component that handles the actual modal dialog. Note that this uses
// position: absolute, so the modal dialog will be relative to the surrounding
// DOM.
export class Modal implements m.ClassComponent<ModalDefinition> {
  private state: 'VISIBLE'|'FADING_OUT'|'DISMISSED' = 'VISIBLE';
  private onClose?: () => void;
  private onCloseCalled = false;

  close() {
    if (this.state === 'VISIBLE') {
      this.state = 'FADING_OUT';
      // The next view pass will kick-off the modalFadeOut CSS animation by
      // appending the .modal-hidden CSS class.
      globals.rafScheduler.scheduleFullRedraw();
    }
  }

  view(vnode: m.Vnode<ModalDefinition>) {
    if (this.state === 'DISMISSED') {
      return null;
    }

    this.onClose = vnode.attrs.onClose;

    const buttons: Array<m.Vnode<Button>> = [];
    for (const button of vnode.attrs.buttons || []) {
      buttons.push(
          m('button.modal-btn',
            {
              class: button.primary ? 'modal-btn-primary' : '',
              id: button.id,
              onclick: () => {
                this.close();
                if (button.action !== undefined) button.action();
              },
            },
            button.text));
    }

    const attrs = vnode.attrs;
    const aria = '[aria-labelledby=mm-title][aria-model][role=dialog]';
    const align = attrs.vAlign === 'TOP' ? '.modal-dialog-valign-top' : '';
    return m(
        `.modal-backdrop${this.state !== 'VISIBLE' ? '.modal-hidden' : ''}`,
        {
          onclick: this.onclick.bind(this),
          onkeyup: this.onkeyupdown.bind(this),
          onkeydown: this.onkeyupdown.bind(this),
          onanimationend: this.onanimationend.bind(this),
          tabIndex: 0,
        },
        m(
            `.modal-dialog${align}${aria}`,
            m(
                'header',
                m('h2', {id: 'mm-title'}, attrs.title),
                m(
                    'button[aria-label=Close Modal]',
                    {onclick: () => this.close()},
                    m.trust('&#x2715'),
                    ),
                ),
            m('main', attrs.content),
            m('footer', buttons),
            ));
  }

  oncreate(vnode: m.VnodeDOM<ModalDefinition>) {
    if (vnode.dom instanceof HTMLElement) {
      // Focus the newly created dialog, so that we react to Escape keydown
      // even if the user has not clicked yet on any element.
      // If there is a primary button, focus that, so Enter does the default
      // action. If not just focus the whole dialog.
      const primaryBtn = vnode.dom.querySelector('.modal-btn-primary');
      if (primaryBtn) {
        (primaryBtn as HTMLElement).focus();
      } else {
        vnode.dom.focus();
      }
      // If the modal dialog is instantiated in a tall scrollable container,
      // make sure to scroll it into the view.
      vnode.dom.scrollIntoView({'block': 'center'});
    }
  }

  onanimationend(e: AnimationEvent) {
    if (e.animationName !== 'modalFadeOut') return;

    // This scheduleFullRedraw is necessary to ensure that we do another draw
    // pass after fading out and remove the `modal-backdrop`. Otherwise we will
    // leave around an opacity:0 layer that absorbs clicks.
    globals.rafScheduler.scheduleFullRedraw();
    this.state = 'DISMISSED';

    // Ensure we call onClose() at most once.
    if (this.onClose !== undefined && !this.onCloseCalled) {
      this.onCloseCalled = true;
      const onClose = this.onClose;
      this.onClose = undefined;
      onClose();
    }
  }

  onclick(e: MouseEvent) {
    e.stopPropagation();
    // Only react when clicking on the backdrop. Don't close if the user clicks
    // on the dialog itself.
    const t = e.target;
    if (t instanceof Element && t.classList.contains('modal-backdrop')) {
      this.close();
    }
  }

  onkeyupdown(e: KeyboardEvent) {
    e.stopPropagation();
    if (e.key === 'Escape' && e.type !== 'keyup') this.close();
  }
}

// This is deliberately NOT a Mithril component. We want to manage the lifetime
// independently (outside of Mithril), so we can render from outside the current
// vdom sub-tree. ModalContainer instances should be singletons / globals.
export class ModalContainer {
  private attrs?: ModalDefinition;
  private generation = 0;


  // This should be called to show a new modal dialog. The modal dialog will
  // be shown the next time something calls render() in a Mithril draw pass.
  // This enforces the creation of a new dialog.
  createNew(attrs: ModalDefinition) {
    this.generation++;
    this.updateVdom(attrs);
  }

  // Updates the current dialog or creates a new one if not existing. If a
  // dialog exists already, this will update the DOM of the existing dialog.
  // This should be called in at view() time by a nested Mithril component which
  // wants to display a modal dialog (but wants it to render outside).
  updateVdom(attrs: ModalDefinition) {
    this.attrs = attrs;
  }

  // This method should be called in the view() method of the Mithril component
  // that will host the DOM elements. For instance, in the case of the
  // full-screen dialog, that is `fullscreenModal` used by pages.ts.
  // e.g.: view() {
  //  return m('main',
  //      ...,
  //      modalContainerInstance.render(),
  //    );
  // }
  render() {
    if (this.attrs === undefined) return null;

    // Here we return an array so that Mithril's diff engine destroys and
    // recreates the component when the generation changes, rather than updating
    // the same component. `key` works only when returning arrays.
    return [m(Modal, {
      ...this.attrs,
      key: this.generation,
      onClose: () => {
        // There are two onClose here:
        // A) The one passed by the caller in attrs.onClose. For instance, when
        //    invoking the one-shot showModal, this is the returned promise.
        // B) This wrapper lambda.
        // Rationale: when the user closes the dialog we want to, in order:
        //  1. Run the fade-out animation.
        //  2. Once the animation is done, destroy the mithril component.
        //     This is achieved by clearing `this.attrs` and re-rendering.
        //  3. Resolve the caller's onClose promise (A).
        const callerOnClose = (this.attrs || {}).onClose;
        this.attrs = undefined;  // Will cause the next render() to return null.
        globals.rafScheduler.scheduleFullRedraw();
        if (callerOnClose !== undefined) {
          callerOnClose();
        }
      },  // onClose.
    })];
  }
}

// This is the default instance used for full-screen modal dialogs.
// page.ts calls `fullscreenModalContainer.render()` in its view() pass.
export const fullscreenModalContainer = new ModalContainer();

export async function showModal(attrs: ModalDefinition): Promise<void> {
  // When using showModal, the caller cannot pass an onClose promise. It should
  // use the returned promised instead. onClose is only for clients using the
  // Mithril component directly.
  assertTrue(attrs.onClose === undefined);
  const promise = defer<void>();
  fullscreenModalContainer.createNew({
    ...attrs,
    onClose: () => promise.resolve(),
  });
  globals.rafScheduler.scheduleFullRedraw();
  return promise;
}
