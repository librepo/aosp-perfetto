import * as m from 'mithril';

// Something to show when there is nothing here
// Features a large icon, followed by some text explaining what went wrong
export interface EmptyStateAttrs {
  icon?: string;
  detail?: string;
}

export class EmptyState implements m.ClassComponent<EmptyStateAttrs> {
  view({attrs}: m.Vnode<EmptyStateAttrs, this>): void|m.Children {
    const {
      icon = 'search',
      detail,
    } = attrs;
    return m(
        '.nothing',
        m('i.material-icons.icon', icon),
        m('.detail', detail),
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
