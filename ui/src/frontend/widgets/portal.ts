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

import * as m from 'mithril';

type Style = string|Partial<CSSStyleDeclaration>;

export interface MountOptions {
  // Optional element to mount to.
  container?: Element;
}

export interface PortalAttrs {
  // Space delimited class list assigned to our portal.
  className?: string;
  // Inline styles forwarded to our portal.
  style?: Style;
  // Called before our portal's content is rendered.
  // This gives us the opportinuty to customise where to mount our portal.
  onBeforeContentMount?: (dom: Element) => MountOptions;
  // Called after our portal is created and its content rendered.
  onContentMount?: (portalElement: HTMLElement) => void;
  // Called before our portal is removed, before content is removed.
  onContentUnmount?: (portalElement: HTMLElement) => void;
  // Called whenever content is updated inside our portal.
  onContentUpdate?: () => void;
}

// A portal renders children into a a div outside of the normal hierarchy of the
// parent component.
// The main reason for doing this is to draw a floating item over the top of the
// other elements, such as a popup menu or dropdown.
// If there are no manually set z-indexes the portal would usually stack on top
// of all other elements on the page by virtue of the fact that it's the last
// element in the document.
// If manual z-indexes have been set on other page elements, then this one's
// z-index might need to be set to be above the others, but at least the
// stacking contexts are easier to manage.
export class Portal implements m.ClassComponent<PortalAttrs> {
  private portalElement?: HTMLElement;
  private containerElement?: Element;

  oncreate({attrs, children, dom}: m.VnodeDOM<PortalAttrs, this>) {
    const {
      onContentMount = () => {},
      onBeforeContentMount = (): MountOptions => ({}),
    } = attrs;

    // Create a new div into which we shall render our portal contents
    this.portalElement = document.createElement('div');

    // Call this callback which gives our owner the opportinity to pass in a
    // custom render target, otherwise we use document.body.
    const {
      container = document.body,
    } = onBeforeContentMount(dom);

    container.appendChild(this.portalElement);
    this.applyPortalProps(attrs);
    this.containerElement = container;

    // Render our children into the portal element
    m.render(this.portalElement, children);

    // At this point, all children of the portal will have had their
    // oncreate() function calls which our owner has no visibility into so we
    // can notify it through this callback.
    onContentMount(this.portalElement);
  }

  onupdate({attrs, children}: m.VnodeDOM<PortalAttrs, this>) {
    const {onContentUpdate = () => {}} = attrs;

    if (this.portalElement) {
      this.applyPortalProps(attrs);
      m.render(this.portalElement, children);
      onContentUpdate();
    }
  }

  onremove({attrs}: m.VnodeDOM<PortalAttrs, this>) {
    const {onContentUnmount = () => {}} = attrs;
    const container = this.containerElement ?? document.body;
    if (this.portalElement) {
      if (container.contains(this.portalElement)) {
        onContentUnmount(this.portalElement);
        // Render null to ensure lifecycle elements are called on all previously
        // rendered vnodes.
        m.render(this.portalElement, null);
        container.removeChild(this.portalElement);
      }
    }
  }

  view() {
    // Render a dummy component so that the dom element passed to lifecycle
    // hooks are defined.
    return m('', {style: {display: 'none'}});
  }

  private applyPortalProps(attrs: PortalAttrs) {
    if (this.portalElement) {
      this.portalElement.className = attrs.className ?? '';
      Object.assign(this.portalElement.style, attrs.style);
    }
  }
}
