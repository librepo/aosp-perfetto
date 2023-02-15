import * as m from 'mithril';
import {Portal} from './portal';

type Style = string|Partial<CSSStyleDeclaration>;

export interface OverlayAttrs {
  showing: boolean;
  onClose?: (e: Event) => void;
  style?: Style;
  // Callback invoked after transition is complete and component is unmounted
  onClosed?: () => void;

  /**
   * Callback invoked when component mounts and transition is complete
   * Passes back DOM element container
   */
  onOpened?: (contentEl: HTMLElement) => void;
}

// An overlay is effectively a managed portal with a show attr and an onClose
// event. When the user mousedown's outside the portal's child content we close.
export class Overlay implements m.ClassComponent<OverlayAttrs> {
  private attrs?: OverlayAttrs;
  private contentElement?: HTMLElement;
  private wasOpen: boolean = false;
  view({attrs, children}: m.Vnode<OverlayAttrs, this>): void|m.Children {
    const {
      style,
      showing,
    } = attrs;

    if (showing) {
      return m(
          Portal,
          {
            style,
            onContentMount: this.onPortalMount,
          },
          children);
    } else {
      return null;
    }
  }

  private onPortalMount = (e: HTMLElement) => {
    this.contentElement = e;
    if (this.attrs!.onOpened) {
      this.attrs!.onOpened(e);
    }
    this.wasOpen = true;
  };

  oncreate({attrs}: m.VnodeDOM<OverlayAttrs, this>) {
    this.attrs = attrs;
    document.addEventListener('mousedown', this.handleDocumentMouseDown);
  }

  onbeforeupdate(
      {attrs}: m.Vnode<OverlayAttrs, this>,
      _: m.VnodeDOM<OverlayAttrs, this>): boolean|void {
    if (!attrs.showing && this.wasOpen) {
      this.wasOpen = false;
      if (this.attrs!.onClosed) {
        this.attrs!.onClosed();
      }
    }
  }

  onupdate({attrs}: m.VnodeDOM<OverlayAttrs, this>) {
    this.attrs = attrs;
  }

  onremove(_: m.VnodeDOM<OverlayAttrs, this>) {
    document.removeEventListener('mousedown', this.handleDocumentMouseDown);
  }

  private handleDocumentMouseDown = (e: MouseEvent) => {
    // Make sure the click was not over our content...
    const el = this.contentElement;
    const isClickOnOverlay = el && el.contains(e.target as HTMLElement);
    if (isClickOnOverlay) {
      return;
    }

    // Call the callback if we have one
    const {showing, onClose} = this.attrs!;
    if (showing) {
      if (onClose) {
        onClose(e);
        m.redraw();
      }
    }
  };
}
