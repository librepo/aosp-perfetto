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

import * as m from 'mithril';

import {assertExists} from '../base/logging';
import {EventSet, Event} from '../common/event_set';
import {BottomTabAdapterAttrs, BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';

interface EventSetTabConfig {
  readonly events: EventSet;
}

export class CountTab extends BottomTab<EventSetTabConfig> {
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

export class KeysTab extends BottomTab<EventSetTabConfig> {
  static readonly kind = 'dev.perfetto.KeysTab';

  private loaded: boolean;
  private keys: Set<string>;

  static create(args: NewBottomTabArgs): KeysTab {
    return new KeysTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loaded = false;
    this.keys = new Set();

    this.config.events.getKeys().then((keys) => {
      this.loaded = true
      this.keys = keys;
    });
  }

  getTitle() {
    return 'Keys';
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    return m('ul', Array.from(this.keys).map((k) => m('li', k)));
  }

  viewTab() {
    return m('.details-panel',
        m('header.overview', m('span', 'Keys')),
        m('.keys-tab', this.renderTabContents()),
    );
  }

  renderTabCanvas(): void {}
}

export class ListTab extends BottomTab<EventSetTabConfig> {
  static readonly ROW_HEIGHT_PX = 20;
  static readonly kind = 'dev.perfetto.ListTab';

  private loaded: boolean;
  private fetchInProgress: boolean;
  private pendingFetch: boolean;
  private count: number;
  private rowOffset: number;
  private rowCount: number;
  private materialised: Event[];
  private scrollContainer?: HTMLElement;
  private boundOnScroll;

  static create(args: NewBottomTabArgs): ListTab {
    return new ListTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loaded = false;
    this.count = 0;
    this.rowOffset = 0;
    this.rowCount = 0;
    this.fetchInProgress = false;
    this.pendingFetch = false;
    this.materialised = [];
    this.load();
    this.boundOnScroll = this.onScroll.bind(this);
   }

  async load() {
    const events = this.config.events;
    this.count = await events.count();
    this.loaded = true
    this.onScroll();
  }

  async fetchVisibleRows() {
    if (!this.loaded || this.scrollContainer === undefined) {
      return;
    }
    const rowHeight = ListTab.ROW_HEIGHT_PX;
    const visibleRowOffset = Math.floor(this.scrollContainer.scrollTop / rowHeight)
    const visibleRowCount = Math.ceil(this.scrollContainer.clientHeight / rowHeight);
    const events = this.config.events;
    const materialised = await events.materialise(['ts'], this.rowOffset, this.rowCount);

    const overFetch = 200;
    this.rowOffset = Math.max(0, visibleRowOffset - overFetch);
    this.rowCount = Math.min(this.count, visibleRowCount + overFetch);
    this.materialised = materialised.events;
  }

  onCreate({dom}: m.CVnodeDOM<BottomTabAdapterAttrs>) {
    this.scrollContainer = assertExists(
        dom.parentElement!.parentElement!.parentElement as HTMLElement);
    this.scrollContainer.addEventListener(
        'scroll', this.boundOnScroll, {passive: true});
    this.onScroll();
  }

  onDestroy() {
    if (this.scrollContainer) {
      this.scrollContainer.removeEventListener('scroll', this.boundOnScroll);
    }
  }

  onScroll() {
    if (this.fetchInProgress) {
      this.pendingFetch = true;
      return;
    }
    this.fetchInProgress = true;
    this.fetchVisibleRows().finally(() => {
      this.fetchInProgress = false;
      if (this.pendingFetch) {
        this.pendingFetch = false;
        this.onScroll();
      }
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  getTitle() {
    return 'List';
  }

  renderRows(): m.Child {
    return m('.list-tab-rows-wrapper', {
        style: {
          top: `${this.rowOffset * ListTab.ROW_HEIGHT_PX}px`
        },
      },
      this.materialised.map((e) => m('.list-tab-row', e.id)),
    );
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    return m('.list-tab', {
      style: {
        height: `${this.count * ListTab.ROW_HEIGHT_PX}px`,
      },
    }, this.renderRows());
  }

  viewTab() {
    return m('.details-panel',
        m('header.overview', m('span', `List ${this.count}`)),
        this.renderTabContents(),
    );
  }

  renderTabCanvas(): void {}
}


bottomTabRegistry.register(CountTab);
bottomTabRegistry.register(KeysTab);
bottomTabRegistry.register(ListTab);

