// Copyright (C) 2024 The Android Open Source Project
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

import {bindMithrilAttrs} from '../../base/mithril_utils';
import {App} from '../../public/app';
import {PerfettoPlugin} from '../../public/plugin';
import {RecordPageV2} from './record_page';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.RecordTraceV2';

  static onActivate(app: App) {
    app.sidebar.addMenuItem({
      section: 'navigation',
      text: 'Record new trace (V2)',
      href: '#!/record',
      icon: 'fiber_smart_record',
      sortOrder: 2,
    });
    app.pages.registerPage({
      route: '/record',
      traceless: true,
      page: bindMithrilAttrs(RecordPageV2, {app}),
    });
  }
}
