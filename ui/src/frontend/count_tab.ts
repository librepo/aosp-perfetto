// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {EventSet} from '../common/event_set';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';

import * as m from 'mithril';

interface CountTabConfig {
  readonly events: EventSet;
}

export class CountTab extends BottomTab<CountTabConfig> {
  static readonly kind = 'dev.perfetto.CountTab';

  private loaded: boolean;
  private count: number;

  static create(args: NewBottomTabArgs): CountTab {
    return new CountTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loaded = false;
    this.count = 0;

    this.config.events.count().then((count) => {
      this.count = count;
      this.loaded = true
    });
  }

  getTitle() {
    return 'Count';
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    return m('h2', this.count);
  }

  viewTab() {
    return m('.details-panel',
        m('header.overview', m('span', 'Count')),
        m('.count-tab', this.renderTabContents()),
    );
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(CountTab);
