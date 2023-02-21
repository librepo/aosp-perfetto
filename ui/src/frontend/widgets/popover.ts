import {createPopper} from '@popperjs/core';
import * as m from 'mithril';
import {Overlay} from './overlay';

export enum PopoverPosition {
  BOTTOM,

  RIGHT,
  RIGHT_START,
  RIGHT_END,

  LEFT,
  LEFT_START,
  LEFT_END,

  TOP,
}

export interface PopoverAttrs {
  position?: PopoverPosition;
  trigger: any;
  shouldShow: boolean;
  onCloseRequested?: () => any;
  onOpenRequested?: () => any;
  [htmlAttrs: string]: any;
}

export class Popover implements m.ClassComponent<PopoverAttrs> {
  private popper?: any;  // TODO(stevegolton) type this correctly...
  private attrs?: PopoverAttrs;
  private triggerElement?: HTMLElement;

  view({attrs, children}: m.CVnode<PopoverAttrs>) {
    const {
      trigger,
      shouldShow,
      onCloseRequested,
      onOpenRequested,
      ...htmlAttrs
    } = attrs;

    // TODO(stevegolton) Remove this outer div
    return [
      m(
          '.perfetto-popover-trigger',
          {
            ref: 'trigger',
            style: {display: 'inline-block'},
            onclick: () => {
              if (shouldShow) {
                if (onCloseRequested) {
                  onCloseRequested();
                }
              } else {
                if (onOpenRequested) {
                  onOpenRequested();
                }
              }
            },
            ...htmlAttrs,
          },
          trigger,
          ),
      m(
          Overlay,
          {
            showing: shouldShow,
            onClose: this.handleClose,
            onOpened: this.handleOpened,
            onClosed: this.handleClosed,
          },
          m(
              '.perfetto-popover',
              {ref: 'popper'},
              m('.arrow[data-popper-arrow]'),
              children,
              ),
          ),
    ];
  }

  oncreate({attrs, dom}: m.VnodeDOM<PopoverAttrs, this>) {
    this.attrs = attrs;
    const triggerEl = this.findRef(dom as HTMLElement, 'trigger');
    if (triggerEl) {
      this.triggerElement = triggerEl;
    }
  }

  onupdate({attrs, dom}: m.VnodeDOM<PopoverAttrs, this>) {
    this.popper && this.popper.update();
    this.attrs = attrs;
    const triggerEl = this.findRef(dom as HTMLElement, 'trigger');
    if (triggerEl) {
      this.triggerElement = triggerEl;
    }
  }

  onremove(_: m.VnodeDOM<PopoverAttrs, this>) {
    this.triggerElement = undefined;
  }

  findRef(dom: HTMLElement, ref: string): HTMLElement|null {
    const query = `[ref=${ref}]`;
    if (dom.matches(query)) {
      return dom;
    } else {
      return dom.querySelector(query);
    }
  }

  private positionToString(pos: PopoverPosition) {
    switch (pos) {
      case PopoverPosition.TOP:
        return 'top';
      case PopoverPosition.BOTTOM:
        return 'bottom';
      case PopoverPosition.LEFT:
        return 'left';
      case PopoverPosition.LEFT_START:
        return 'left-start';
      case PopoverPosition.LEFT_END:
        return 'left-end';
      case PopoverPosition.RIGHT:
        return 'right';
      case PopoverPosition.RIGHT_START:
        return 'right-start';
      case PopoverPosition.RIGHT_END:
        return 'right-end';
      default:
        throw new Error('No such enum!');
    }
  }

  private handleClose = (e: Event) => {
    const target = e.target as HTMLElement;
    const el = this.triggerElement;

    const isClickOnTrigger = el && (el.contains(target) || el === target);
    if (isClickOnTrigger) {
      return;
    }

    const {
      onCloseRequested,
    } = this.attrs!;

    if (onCloseRequested) {
      onCloseRequested();
    }
  };

  private handleOpened = (dom: HTMLElement) => {
    const popoverElement = this.findRef(dom, 'popper');

    if (!this.triggerElement || !popoverElement) {
      return;
    }

    const {
      position = PopoverPosition.BOTTOM,
    } = this.attrs!;

    this.popper = createPopper(this.triggerElement, popoverElement, {
      placement: this.positionToString(position),
      modifiers: [
        {
          name: 'offset',
          options: {
            offset: [0, 8],
          },
        },
        {
          name: 'preventOverflow',
          options: {
            padding: 10,
          },
        },
      ],
    });
  };

  private handleClosed = () => {
    this.popper && this.popper.destroy();
  };
}
