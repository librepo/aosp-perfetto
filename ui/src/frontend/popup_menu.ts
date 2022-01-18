import * as m from 'mithril';
import {globals} from './globals';

interface PopupMenuItem {
  text: string;
  callback: () => void;
}

interface PopupMenuButtonAttrs {
  icon: string;
  items: PopupMenuItem[];
}

// To ensure having at most one popup menu on the screen at a time, we need to
// listen to click events on the whole page and close currently opened popup, if
// there's any. This class, used as a singleton, does exactly that.
class PopupHolder {
  popup: PopupMenuButton|null = null;
  initialized = false;

  constructor() {
    window.addEventListener('click', (e: MouseEvent) => {
      // Only handle those events that are not part of dropdown menu themselves.
      const hasDropdown =
          e.composedPath().find(PopupHolder.isDropdownElement) !== undefined;
      if (!hasDropdown) {
        this.ensureHidden();
      }
    });
  }

  static isDropdownElement(target: EventTarget) {
    if (target instanceof HTMLElement) {
      return target.tagName === 'DIV' && target.classList.contains('dropdown');
    }
    return false;
  }

  ensureHidden() {
    if (this.popup !== null) {
      this.popup.setVisible(false);
      this.popup = null;
    }
  }

  showPopup(popup: PopupMenuButton) {
    this.ensureHidden();
    this.popup = popup;
  }
}

const overlayHolder = new PopupHolder();

export class PopupMenuButton implements m.ClassComponent<PopupMenuButtonAttrs> {
  popupShown = false;

  setVisible(visible: boolean) {
    this.popupShown = visible;
    if (this.popupShown) {
      overlayHolder.showPopup(this);
    } else {
      overlayHolder.popup = null;
    }
    globals.rafScheduler.scheduleFullRedraw();
  }

  view(vnode: m.Vnode<PopupMenuButtonAttrs, this>) {
    return m(
        '.dropdown',
        m('i.material-icons',
          {
            onclick: () => {
              this.setVisible(!this.popupShown);
            }
          },
          vnode.attrs.icon),
        m(this.popupShown ? '.menu.opened' : '.menu.closed',
          vnode.attrs.items.map(
              item =>
                  m('button',
                    {
                      onclick: () => {
                        item.callback();
                        // Hide the menu item after the action has been invoked
                        this.setVisible(false);
                      }
                    },
                    item.text))));
  }
}
