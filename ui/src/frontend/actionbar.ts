import * as m from 'mithril';
import {globals} from './globals';
import {CheckBox} from './util/checkbox';

class FilterPillState {
  currentState: PillActivityStateEnum;
  filterName: string;
  type: 'checkbox'|'radio';
  searchable: boolean;
  options: Array<DropdownOptionAttrs>|null;

  constructor(
      currentState?: PillActivityStateEnum, filterName?: string,
      type?: 'checkbox'|'radio', searchable?: boolean,
      options?: Array<DropdownOptionAttrs>) {
    this.currentState = currentState ?? PillActivityStateEnum.INACTIVE;
    this.filterName = filterName ?? 'No filter';
    this.type = type ?? 'checkbox';
    this.searchable = searchable ?? false;
    this.options = options ?? null;
  }

  setCurrentState = (newState: PillActivityStateEnum) => {
    this.currentState = newState;
  };
}

enum PillActivityStateEnum {
  INACTIVE = 'inactive',
  ACTIVE = 'active',
  OPEN = 'open',
  DRAGGED = 'dragged'
}

interface FilterPillAttrs {
  currentState: PillActivityStateEnum;
  filterName: string;
  type: 'checkbox'|'radio';
  searchable: boolean;
  options: Array<DropdownOptionAttrs>|null;
}

interface DropdownOptionAttrs {
  title: string;
  selected: boolean;
}

const FilterPill = () => {
  let localState = new FilterPillState();
  return {
    oninit: (vnode: m.Vnode<FilterPillAttrs>) => {
      if (vnode.attrs) {
        const {currentState, type, searchable} = vnode.attrs;
        const testTracks: Array<DropdownOptionAttrs> = [
          {title: 'track 1', selected: false},
          {title: 'track 2', selected: false},
          {title: 'track 3', selected: false},
          {title: 'track 4', selected: false},
        ];
        localState = new FilterPillState(
            currentState, 'Processes', type, searchable, testTracks);
      }
    },
    view: () => {
      const moduleToDisplay = () => {
        switch (localState.currentState) {
          case PillActivityStateEnum.INACTIVE:
            return m(
                'i.material-icons',
                {class: 'arrow-down'},
                'keyboard_arrow_down');
          case PillActivityStateEnum.ACTIVE:
            return m(
                'i.material-icons',
                {
                  class: 'close',
                  onclick: (event: Event) => {
                    event.stopPropagation();
                    localState.setCurrentState(PillActivityStateEnum.INACTIVE);
                    globals.rafScheduler.scheduleFullRedraw();
                  },
                },
                'close');
          case PillActivityStateEnum.OPEN:
            return m(DropDownSelect(localState));
          default:
            return null;
        }
      };

      return m(
          'div',
          {
            class: `action-pill ${localState.currentState}`,
            onclick: (event: Event) => {
              event.stopPropagation();
              localState.setCurrentState(PillActivityStateEnum.OPEN);
              globals.rafScheduler.scheduleFullRedraw();
            },
          },
          m('span.action-pill-lable', `${localState.filterName}`),
          moduleToDisplay());
    },
  };
};

const DropDownSelect = (state: FilterPillState) => {
  return {
    view: () => {
      const array = [];
      if (globals.state.trackGroups) {
        for (const group of Object.values(globals.state.trackGroups)) {
          array.push(group);
        }
      }
      console.log(
          'OK SO ARRAY HERE IS:',
          globals.state.trackGroups,
          state,
          globals.state);
      return m(
          'div',
          {class: 'dropdown'},
          m(DropdownHeader(state)),
          array.map((item) => {
            return m(CheckBox(item.name, item.hidden));
          }),
      );
    },
  };
};

const DropdownHeader = (state: FilterPillState) => {
  return {
    view: () =>
        m('div',
          {class: 'dropdown-header'},
          [
            state.searchable ?
                m('input', {class: 'dropdown-header__search', type: 'text'}) :
                m('span', {class: 'dropdown-header__title'}, state.filterName),
            m('i.material-icons',
              {
                class: 'dropdown-header__close',
                onclick: (event: Event) => {
                  event.stopPropagation();
                  state.setCurrentState(PillActivityStateEnum.ACTIVE);
                  globals.rafScheduler.scheduleFullRedraw();
                },
              },
              'close'),
          ]),
  };
};

export class ActionBar implements m.ClassComponent {
  view() {
    return m(
        '.action-bar',
        m(FilterPill),
    );
  }
};
