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

// import {Actions} from '../common/actions';

// import {globals} from './globals';
import {createPage} from './pages';

const metricResultJsoned = {
  "console_error_metric": {
    "all_errors": "0",
    "js_errors": "0",
    "network_errors": "0"
  }
};

export const MetricsPage = createPage({
  view() {
    return m(
        '.metrics-page',
        m('select',
          m('option', {value: 'foo'}, 'Foo'),
          m('option', {value: 'bar'}, 'Bar'),
        ),
        m('button', 'Run'),
        m('pre', JSON.stringify(metricResultJsoned, null, 2)),
    );
  }
});
