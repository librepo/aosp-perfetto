import m from 'mithril';

import {Button} from './button';
import {Form, FormButtonBar} from './form';
import {Popup, PopupPosition} from './popup';

export interface PopupFormAttrs {
  // The element used to open and close the popup, and the target which the near
  // which the popup should hover.
  // Beware this element will have its `onclick`, `ref`, and `active` attributes
  // overwritten.
  trigger: m.Vnode<any, any>;
  // Which side of the trigger to place to popup.
  // Defaults to "Auto"
  position?: PopupPosition;
  // Text to show on the form's "submit" button.
  submitLabel?: string;
  // Icon to show on the form's "submit" button.
  submitIcon?: string;
  // Text to show on the form's "cancel" button.
  cancelLabel?: string;
  // Action to take when the form is submitted either by the enter key or
  // the submit button.
  onSubmit?: () => void;
}

// This widget wraps a Form within a Popup, and resetricts some creative freedom
// in order to make the interface easier to use.
//
// This popup assumes the form will have two buttons - a cancel and a submit
// button - in the form's button bar, however the text and icons are still
// configurable.
//
// When the form is submitted either via the user presing the the submit button,
// or by the enter key, the onSubmit callback is called and the popup closed,
// which forgets the form's contents (unless the form state is managed
// elsewhere).
//
// When the form is cancelled, either via the user pressing the cancel button,
// the escape key, or by clicking outside the form, the popup is closed and the
// form's content lost (unless the form state is managed elsewhere).

export class PopupForm implements m.ClassComponent<PopupFormAttrs> {
  view({attrs, children}: m.CVnode<PopupFormAttrs>) {
    const {
      trigger,
      position = undefined,
      submitIcon = undefined,
      submitLabel = 'OK',
      cancelLabel,
      onSubmit = () => {},
    } = attrs;

    return m(
        Popup,
        {trigger, position, closeOnEscape: true, closeOnOutsideClick: true},
        m(
            Form,
            {
              className: 'pf-popup-form',
            },
            children,
            m(
                FormButtonBar,
                m(Button, {
                  label: submitLabel,
                  rightIcon: submitIcon,
                  className: 'pf-close-parent-popup-on-click',
                  onclick: (e: Event) => {
                    e.preventDefault();
                    onSubmit();
                  },
                }),
                // This cancel button just closes the popup
                cancelLabel && m(Button, {
                  label: cancelLabel,
                  className: 'pf-close-parent-popup-on-click',
                  minimal: true,
                  onclick: (e: Event) => {
                    e.preventDefault();
                  },
                }),
                ),
            ));
  }
}
