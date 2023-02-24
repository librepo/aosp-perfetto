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

export interface EmptyStateAttrs {
  icon?: string;
  header?: string;
}

// Something to show when there's nothing there.
// Features a large icon, followed by some text explaining what went wrong.
export class EmptyState implements m.ClassComponent<EmptyStateAttrs> {
  view({attrs, children}: m.Vnode<EmptyStateAttrs, this>): void|m.Children {
    const {
      icon = 'search',  // Default icon
      header,
    } = attrs;
    return m(
        '.pf-empty-state',
        m('i.material-icons', icon),
        header && m('span.pf-empty-state-header', header),
        m('div.pf-empty-state-content', children),
    );
  }

  renderDetail(detail?: string) {
    if (detail) {
      return m('.detail', detail);
    } else {
      return null;
    }
  }
}
