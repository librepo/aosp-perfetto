import * as m from 'mithril';

export interface InputAttrs {
  onchange?: (e: Event) => void;
  oninput?: (e: Event) => void;
  value?: string|number;
  [htmlAttrs: string]: any;
}

export class Input implements m.ClassComponent<InputAttrs> {
  view({attrs}: m.CVnode<InputAttrs>) {
    const {...htmlAttrs} = attrs;
    return m('input.perfetto-input.perfetto-control', {...htmlAttrs});
  }
}
