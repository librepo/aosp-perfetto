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

import {createPopper, Instance} from '@popperjs/core';
import * as m from 'mithril';
import {assertExists} from '../../base/logging';
import {globals} from '../globals';
import {Portal} from './portal';

function isOrContains(container: HTMLElement, target: HTMLElement) {
  return container === target || container.contains(target);
}

function findRef(dom: HTMLElement, ref: string): HTMLElement|null {
  const query = `[ref=${ref}]`;
  if (dom.matches(query)) {
    return dom;
  } else {
    return dom.querySelector(query);
  }
}

function safeCall(callable: any, ...args: any) {
  if (callable) {
    callable(...args);
  }
}

export enum PopupPosition {
  Auto = 'auto',
  AutoStart = 'auto-start',
  AutoEnd = 'auto-end',
  Top = 'top',
  TopStart = 'top-start',
  TopEnd = 'top-end',
  Bottom = 'bottom',
  BottomStart = 'bottom-start',
  BottomEnd = 'bottom-end',
  Right = 'right',
  RightStart = 'right-start',
  RightEnd = 'right-end',
  Left = 'left',
  LeftStart = 'left-start',
  LeftEnd = 'left-end',
}

type OnChangeCallback = (shouldOpen: boolean) => void;

export interface PopupAttrs {
  // Which side of the trigger to place to popup.
  // Defaults to "Auto"
  position?: PopupPosition;
  // The element used to open and close the popup, and the target which the near
  // which the popup should hover.
  // Beware this element will have its `onclick`, `ref`, and `active` attributes
  // overwritten.
  trigger: m.Vnode<any, any>;
  // Close when the escape key is pressed
  // Defaults to true.
  closeOnEscape?: boolean;
  // Close on mouse down somewhere other than the popup or trigger.
  // Defaults to true.
  closeOnOutsideClick?: boolean;
  // Controls whether the popup is open or not.
  // If omitted, the popup operates in uncontrolled mode.
  isOpen?: boolean;
  // Called when the popup isOpen state should be changed in controlled mode.
  onChange?: OnChangeCallback;
}

// A popup is a portal whose position is dynamically updated so that it floats
// next to a trigger element. It is also styled with a nice backdrop, and
// a little arrow pointing at the trigger element.
// Useful for displaying things like popup menus.
export class Popup implements m.ClassComponent<PopupAttrs> {
  private isOpen: boolean = false;
  private triggerElement?: HTMLElement;
  private popupElement?: HTMLElement;
  private popper?: Instance;
  private onChange?: OnChangeCallback;

  view({attrs, children}: m.CVnode<PopupAttrs>) {
    const {
      trigger,
      position = PopupPosition.Auto,
      isOpen = this.isOpen,
      onChange,
    } = attrs;

    this.isOpen = isOpen;
    this.onChange = onChange;

    return [
      this.renderTrigger(trigger),
      isOpen && this.renderPopup(position, children),
    ];
  }

  private renderTrigger(trigger: m.Vnode<any, any>) {
    trigger.attrs = {
      ...trigger.attrs,
      ref: 'trigger',
      onclick: () => {
        safeCall(this.onChange, !this.isOpen);
        this.isOpen = !this.isOpen;
        globals.rafScheduler.scheduleFullRedraw();
      },
      active: this.isOpen,
    };
    return trigger;
  }

  private renderPopup(position: PopupPosition, children: any) {
    const portalAttrs = {
      onContentMount: (dom: HTMLElement) => {
        const popupEl = findRef(dom, 'popup');
        if (popupEl) {
          this.popupElement = popupEl;
        }
        this.initPopper(position);
      },
      onContentUnmount: () => {
        this.destroyPopper();
      },
    };
    return m(
        Portal,
        portalAttrs,
        m(
            '.pf-popup[ref=popup]',
            m('.pf-popup-arrow[data-popper-arrow]'),
            children,
            ),
    );
  }

  oncreate({dom, attrs}: m.VnodeDOM<PopupAttrs, this>) {
    const triggerElement = findRef(dom as HTMLElement, 'trigger');
    if (triggerElement) {
      this.triggerElement = triggerElement;
    }
    this.initDocumentEvents(attrs);
  }

  private initDocumentEvents(attrs: PopupAttrs) {
    document.removeEventListener('mousedown', this.handleDocMouseDown);
    document.removeEventListener('keydown', this.handleDocKeyPress);
    const {
      closeOnEscape = true,
      closeOnOutsideClick = true,
    } = attrs;
    closeOnOutsideClick &&
        document.addEventListener('mousedown', this.handleDocMouseDown);
    closeOnEscape &&
        document.addEventListener('keydown', this.handleDocKeyPress);
  }

  private initPopper(position: PopupPosition) {
    const trigger = assertExists(this.triggerElement);
    const popup = assertExists(this.popupElement);
    this.popper = createPopper(trigger, popup, this.popperOptions(position));
  }

  private popperOptions(position: PopupPosition) {
    return {
      placement: position,
      modifiers: [
        {
          name: 'offset',
          options: {
            offset: [0, 8],  // Allows room for the arrow
          },
        },
        {
          name: 'preventOverflow',
          options: {
            padding: 8,  // Arbitrary spacing between the popup and vp edge
          },
        },
      ],
    };
  }

  private updatePopper(attrs: PopupAttrs) {
    const {
      position = PopupPosition.Auto,
    } = attrs;
    this.popper && this.popper.setOptions(this.popperOptions(position));
  }

  onupdate({attrs}: m.VnodeDOM<PopupAttrs, this>) {
    this.initDocumentEvents(attrs);
    this.updatePopper(attrs);
  }

  private handleDocMouseDown = (e: Event) => {
    const target = e.target as HTMLElement;
    const isClickOnTrigger =
        this.triggerElement && isOrContains(this.triggerElement, target);
    const isClickOnPopup =
        this.popupElement && isOrContains(this.popupElement, target);

    if (isClickOnPopup || isClickOnTrigger) {
      return;
    }

    safeCall(this.onChange, false);
    this.isOpen = false;
    globals.rafScheduler.scheduleFullRedraw();
  };

  private handleDocKeyPress = (e: KeyboardEvent) => {
    if (e.key === 'Escape' && this.isOpen) {
      safeCall(this.onChange, false);
      this.isOpen = false;
      globals.rafScheduler.scheduleFullRedraw();
    }
  };

  private destroyPopper() {
    this.popper && this.popper.destroy();
  }

  onremove(_: m.VnodeDOM<PopupAttrs, this>) {
    this.triggerElement = undefined;
    document.removeEventListener('mousedown', this.handleDocMouseDown);
    document.removeEventListener('keydown', this.handleDocKeyPress);
  }
}
