import * as m from 'mithril';

export interface CheckboxAttrs {
  label?: string;
  checked?: boolean;
  onchange?: (e: Event) => void;
  [htmlAttrs: string]: any;
}

export class Checkbox implements m.ClassComponent<CheckboxAttrs> {
  view({attrs}: m.CVnode<CheckboxAttrs>) {
    const {label, checked, ...htmlAttrs} = attrs;
    return m(
        'label.perfetto-checkbox',
        {...htmlAttrs},
        m('input[type=checkbox]', {checked}),
        m('span'),
        label,
    );
  }
}
