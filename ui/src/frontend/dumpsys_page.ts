// Copyright (C) 2020 The Android Open Source Project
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

import {Actions} from '../common/actions';
import {globals} from './globals';
import {createPage} from './pages';

function getCurrSelectedService() {
  const {availableDumps: availableServices, selectedIndex} = globals.state.dumpsys;
  if (!availableServices) return undefined;
  if (selectedIndex === undefined) return undefined;
  return availableServices[selectedIndex];
}

class DumpsysOutput implements m.ClassComponent {
  view() {
    const dumpsysResult = globals.dumpsysResult;
    if (dumpsysResult === undefined) return undefined;
    const currSelection = getCurrSelectedService();
    if (!(dumpsysResult && dumpsysResult.service_name === currSelection)) {
      return undefined;
    }
    if (dumpsysResult.error !== undefined) {
      return m('pre.dumpsys-error', dumpsysResult.error);
    }
    if (dumpsysResult.resultString !== undefined) {
      return m('pre', dumpsysResult.resultString);
    }
    return undefined;
  }
}

class DumpsysPicker implements m.ClassComponent {
  view() {
    const {availableDumps: availableServices, selectedIndex} = globals.state.dumpsys;
    if (availableServices === undefined) return 'Loading services...';
    if (availableServices.length === 0) return 'No services available';
    if (selectedIndex === undefined) {
      throw Error('Should not happen when availableServices is non-empty');
    }
    globals.dispatch(Actions.setDumpsysSelectedIndex(
      { index: selectedIndex }));
    globals.dispatch(Actions.requestSelectedDump({}))


    return m('div', [
      'Select a service:',
      m('select',
        {
          selectedIndex: globals.state.dumpsys.selectedIndex,
          onchange: (e: InputEvent) => {
            globals.dispatch(Actions.setDumpsysSelectedIndex(
              { index: (e.target as HTMLSelectElement).selectedIndex }));
            globals.dispatch(Actions.requestSelectedDump({}))
          },
        },
        availableServices.map(
          (service) => m('option', { value: service, key: service }, service))),
    ]);
  }
}

export const DumpsysPage = createPage({
  view() {
    return m(
        '.dumpsys-page',
        m(DumpsysPicker),
        m(DumpsysOutput),
    );
  },
});
