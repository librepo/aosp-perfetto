import * as m from 'mithril';

export const CheckBox = (label: string, value: boolean) => {
  return {
    view: () => {
      console.log('VALUE', label);
      return m(
          'div',
          {
            class: 'checkbox-wrapper',
            onclick: (event: Event) => {
              console.log('CLICKED', value, event);
              value = !value;
            },
          },
          [
            m('input', {id: label, type: 'checkbox'}),
            m('label',
              {
                for: label,
              },
              label),
          ],
      );
    },
  };
};
