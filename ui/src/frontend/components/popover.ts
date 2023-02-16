import {createPopper} from '@popperjs/core';
import * as m from 'mithril';
// import './popover.scss';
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
  private popover?: any;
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
    return m(
        'div',
        m(
            '.perfetto-popover-trigger#trigger',
            {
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
                console.log('Popover trigger clicked');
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
                '.perfetto-popover#popper',
                m('.arrow[data-popper-arrow]'),
                children,
                ),
            ));
  }

  oncreate({attrs, dom}: m.VnodeDOM<PopoverAttrs, this>) {
    this.attrs = attrs;
    this.triggerElement = dom.querySelector('#trigger')!;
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

  private handleOpened = (_: HTMLElement) => {
    // TODO(stevegolton) use this.triggerElement???
    const trig = document.querySelector('#trigger') as HTMLElement;

    // TODO(stevegolton) use the HTMLElement passed into this function
    this.popover = document.querySelector('#popper') as HTMLElement;

    const {
      position = PopoverPosition.BOTTOM,
    } = this.attrs!;

    this.popper = createPopper(trig, this.popover, {
      placement: this.positionToString(position),
      modifiers: [
        {
          name: 'offset',
          options: {
            offset: [0, 8],
          },
        },
      ],
    });
  };

  private handleClosed = () => {
    this.popper && this.popper.destroy();
  };

  onupdate({attrs, dom}: m.VnodeDOM<PopoverAttrs, this>) {
    this.popper && this.popper.update();
    this.attrs = attrs;

    // TODO(stevegolton) use a ref or something
    this.triggerElement = dom.querySelector('#trigger')!;
  }

  onremove(_: m.VnodeDOM<PopoverAttrs, this>) {
    this.triggerElement = undefined;
  }
}
