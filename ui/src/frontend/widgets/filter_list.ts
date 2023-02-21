import * as m from 'mithril';
import {Button} from './button';
import {Checkbox} from './checkbox';
import {ControlGroup} from './control_group';
import {EmptyState} from './empty_state';
import {Input} from './input';

function isFunction(value: any): value is Function {
  return typeof value === 'function';
}

function safeCall(func: any, ...args: any[]) {
  if (isFunction(func)) {
    return func(...args);
  }
}

export interface FilterItem {
  id: string;
  display: string;
  checked: boolean;
}

export interface FilterItemChange {
  id: string;
  checked: boolean;
}

export interface FilterListAttrs {
  items: FilterItem[];
  onchange: (diffs: FilterItemChange[]) => void;
  searchText: string;
  onSearchUpdated: (search: string) => void;
  showCheckedItemsAtTop?: boolean;
}

// A component which shows a list of items with checkboxes, allowing the user to
// select from the list which ones they want to be selected.
// Also provides search functionality.
// This component is entirely controlled and callbacks must be supplied for when
// the selected items changes, and when the search term changes.
// There is an optional boolean flag to enable repeating the selected items at
// the top of the list for easy access - defaults to false.
export class FilterList implements m.ClassComponent<FilterListAttrs> {
  view({attrs}: m.CVnode<FilterListAttrs>) {
    const {
      items,
      onchange,
      searchText,
    } = attrs;

    const filteredItems = items.filter(({display}) => {
      return display.includes(searchText);
    });

    const allChecked = filteredItems.every(({checked}) => checked);
    const anyChecked = filteredItems.some(({checked}) => checked);
    const any = filteredItems.length > 0;
    const searching = searchText !== '';

    return m(
        '.perfetto-filter-list',
        this.renderSearchBox(attrs),
        m(
            ControlGroup,
            {spaced: true, class: 'group-select-buttons'},
            any && m(Button, {
              onclick: () => {
                const diffs = filteredItems.filter(({checked}) => checked)
                                  .map(({id}) => ({id, checked: false}));
                safeCall(onchange, diffs);
              },
              label: searching ? 'Remove All Results' : 'Remove All',
              disabled: !anyChecked,
              // icon: 'deselect', // <-- needs newer version of material icons
            }),
            any && m(Button, {
              onclick: () => {
                const diffs = filteredItems.filter(({checked}) => !checked)
                                  .map(({id}) => ({id, checked: true}));
                safeCall(onchange, diffs);
              },
              label: searching ? 'Add All Results' : 'Add All',
              disabled: allChecked,
              // icon: 'select_all',
            }),
            ),
        m(
            '.perfetto-list',
            this.renderCheckedItems(attrs, filteredItems),
            this.renderItems(attrs, filteredItems),
            ),
    );
  }

  private renderSearchBox(attrs: FilterListAttrs) {
    const {
      onSearchUpdated,
      searchText,
    } = attrs;

    return m(
        ControlGroup,
        {spaced: false, class: 'search-bar'},
        m(Input, {
          oninput: (event: Event) => {
            const eventTarget = event.target as HTMLTextAreaElement;
            safeCall(onSearchUpdated, eventTarget.value);
          },
          value: searchText,
          placeholder: 'Search...',
          style: {
            flexGrow: 1,
          },
        }),
        this.renderClearButton(attrs),
    );
  }

  private renderClearButton(attrs: FilterListAttrs) {
    const {
      searchText,
      onSearchUpdated,
    } = attrs;

    if (searchText != '') {
      return m(Button, {
        onclick: () => {
          safeCall(onSearchUpdated, '');
        },
        label: '',
        icon: 'close',
        minimal: true,
      });
    } else {
      return null;
    }
  }

  private renderCheckedItems(
      attrs: FilterListAttrs, filteredItems: FilterItem[]) {
    const {
      onchange,
      showCheckedItemsAtTop = false,
    } = attrs;

    if (!showCheckedItemsAtTop) {
      return null;
    }

    const checkedItems = filteredItems.filter(({checked}) => checked);
    if (checkedItems.length == 0) {
      return null;
    }

    return m(
        '',
        checkedItems.map(({display, id}) => {
          return m(
              '',
              m(Checkbox, {
                checked: true,
                onchange: () => {
                  safeCall(onchange, [{id, checked: false}]);
                },
                label: display,
              }),
          );
        }),
        m('br'),
    );
  }

  private renderItems(attrs: FilterListAttrs, filteredItems: FilterItem[]) {
    const {
      onchange,
      searchText,
    } = attrs;

    if (filteredItems.length === 0) {
      return m(EmptyState, {
        detail: `No results for '${searchText}'`,
      });
    }

    return filteredItems.map((item) => {
      const {checked, display, id} = item;
      return m(Checkbox, {
        checked,
        style: {display: 'block'},
        onchange: () => {
          safeCall(onchange, [{id, checked: !checked}]);
        },
        label: display,
      });
    });
  }
}
