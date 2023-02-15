import * as m from 'mithril';

type Style = string|Partial<CSSStyleDeclaration>;

export interface PortalAttrs {
  // Inline styles
  style?: Style;

  // Callback for when the content has been mounted in the portal
  onContentMount?: (rootElement: HTMLElement) => void;
}

// A portal mounts children to a div outside the normal flow of the page.
// This implementation attaches a div to the body.
export class Portal implements m.ClassComponent<PortalAttrs> {
  private rootElement?: HTMLElement;
  private component?: m.Component;

  oncreate({attrs, children}: m.VnodeDOM<PortalAttrs, this>) {
    // Create a new div, assigning styles from our attrs
    const rootElement = document.createElement('div');
    Object.assign(rootElement.style, attrs.style);

    // Attach it to the body of the document
    document.body.appendChild(rootElement);

    this.rootElement = rootElement;

    // Create a noddy component which just returns the children passed to
    // the portal
    this.component = {
      view: () => children,
    };

    // Mount this component in the root element
    m.mount(this.rootElement, this.component);

    // At this point, all children of the portal will have had their
    // oncreate() function calls which the owner of portal has no visibility
    // into so we can notify it through the callback if one exists
    if (attrs.onContentMount) {
      attrs.onContentMount(this.rootElement);
    }
  }

  onbeforeupdate({children}: m.Vnode<PortalAttrs>) {
    // We need to jump in before view is called to replace our pseudo view
    // component, updating its children to ours...
    if (!this.component) {
      return false;
    }
    this.component.view = () => children;
    return true;
  }

  onupdate({attrs}: m.VnodeDOM<PortalAttrs, this>) {
    // We can now update the styles
    Object.assign(this.rootElement!.style, attrs.style);
  }

  onremove(_: m.VnodeDOM<PortalAttrs, this>) {
    // If the body contains our rootelement, unmount it (mount null?) and
    // remove the div from the root element
    if (document.body.contains(this.rootElement!)) {
      m.mount(this.rootElement!, null);
      document.body.removeChild(this.rootElement!);
    }
  }

  view(_: m.Vnode<PortalAttrs, this>): void|m.Children {
    // We can return nothing here, we just want to get involved with
    // lifecycle events
    return null;
  }
}
