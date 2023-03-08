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
import {EventSet, Event, AggregationFunction, Direction, v} from '../common/event_set';
import {BottomTabAdapterAttrs, BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';
import {MultiSelect, MultiSelectDiff, Option} from './widgets/multiselect';
import {PopupPosition} from './widgets/popup';
import {Button} from './widgets/button';

enum ColumnSortDirection {
  None = 1,
  Down = 2,
  Up = 3,
}

interface ColumnOption extends Option {
  sort: ColumnSortDirection;
}

interface AggregationOption extends Option {
  aggregation: AggregationFunction;
}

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
    return m('.details-panel.event-set-tab',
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
    return m('.details-panel.event-set-tab',
        m('header.overview', m('span', 'Keys')),
        m('.keys-tab', this.renderTabContents()),
    );
  }

  renderTabCanvas(): void {}
}

export class ListTab extends BottomTab<EventSetTabConfig> {
  static readonly ROW_HEIGHT_PX = 20;
  static readonly HEADER_PX = 80;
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
  private columns: Map<string, ColumnOption>;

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
    this.columns = new Map<string, ColumnOption>();
    this.columns.set('id', {
        id: 'id',
        name: 'id',
        checked: true,
        sort: ColumnSortDirection.None,
    });
   }

  async load() {
    const events = this.config.events;
    this.count = await events.count();
    const keys = await events.getKeys();
    for (const key of keys) {
      this.columns.set(key, {
          id: key,
          name: key,
          checked: false,
          sort: ColumnSortDirection.None,
      });
    }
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
    let events = this.config.events;
    const columns = Array.from(this.columns.values()).filter((c) => c.checked);
    const keys = columns.map((c) => c.id);
    for (const column of columns) {
      if (column.sort === ColumnSortDirection.None) {
        continue;
      }
      events = events.sort({
        direction: column.sort === ColumnSortDirection.Down ? Direction.Descending : Direction.Ascending,
        expression: v(column.id),
      });
    }
    const materialised = await events.materialise(keys, this.rowOffset, this.rowCount);

    const overFetch = 100;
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
    const keys = Array.from(this.columns.values()).filter((c) => c.checked).map((c) => c.id);
    return m('.list-tab-rows-wrapper', {
        style: {
          top: `${ListTab.HEADER_PX + this.rowOffset * ListTab.ROW_HEIGHT_PX}px`
        },
      },
      this.materialised.map((e) => m('.list-tab-row',
        keys.map((k) => m('span.list-tab-cell', String(e[k]))),
      )),
    );
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    const columns = Array.from(this.columns.values()).filter((c) => c.checked);
    return m('.list-tab', {
      style: {
        height: `${ListTab.HEADER_PX + this.count * ListTab.ROW_HEIGHT_PX}px`,
      },
    },
    m('.list-tab-header',
      columns.map((c) => m('span.list-tab-cell', m(Button, {
        label: c.id,
        compact: true,
        icon: (c.sort === ColumnSortDirection.None) ? undefined : ((c.sort === ColumnSortDirection.Up) ? 'expand_more' : 'expand_less'),
        onclick: () => {
          if (c.sort === ColumnSortDirection.None) {
            c.sort = ColumnSortDirection.Down;
          } else if (c.sort === ColumnSortDirection.Down) {
            c.sort = ColumnSortDirection.Up;
          } else {
            c.sort = ColumnSortDirection.None;
          }
          this.onScroll();
          globals.rafScheduler.scheduleFullRedraw();
        },
      }))),
    ),
    this.renderRows());
  }

  viewTab() {
    return m('.details-panel.event-set-tab',
        m('header.overview.event-set-tab-header',
          m('span', `List ${this.count}`),
          m(MultiSelect, {
            options: Array.from(this.columns.values()),
            label: 'Column',
            icon: 'add',
            popupPosition: PopupPosition.Top,
            onChange: (diffs: MultiSelectDiff[]) => {
              diffs.forEach(({id, checked}) => {
                this.columns.get(id)!.checked = checked;
              });
              this.onScroll();
              globals.rafScheduler.scheduleFullRedraw();
            },
          }),
          m(Button, {
            icon: 'refresh',
            onclick: () => this.onScroll(),
          }),
        ),
        this.renderTabContents(),
    );
  }

  renderTabCanvas(): void {}
}

export class PivotTab extends BottomTab<EventSetTabConfig> {
  static readonly ROW_HEIGHT_PX = 20;
  static readonly HEADER_PX = 80;
  static readonly kind = 'dev.perfetto.PivotTab';

  private loaded: boolean;
  private fetchInProgress: boolean;
  private pendingFetch: boolean;
  private count: number;
  private rowOffset: number;
  private rowCount: number;
  private materialised: Event[];
  private scrollContainer?: HTMLElement;
  private boundOnScroll;
  private pivots: Map<string, ColumnOption>;
  private aggregations: Map<string, AggregationOption>;

  static create(args: NewBottomTabArgs): PivotTab {
    return new PivotTab(args);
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
    this.pivots = new Map<string, ColumnOption>();
    this.aggregations = new Map<string, AggregationOption>();
   }

  async load() {
    const events = this.config.events;
    this.count = await events.count();
    const keys = await events.getKeys();
    for (const key of keys) {
      this.pivots.set(key, {
          id: key,
          name: key,
          checked: false,
          sort: ColumnSortDirection.None,
      });
      this.aggregations.set(key, {
          id: key,
          name: key,
          checked: false,
          aggregation: AggregationFunction.Count,
      });
    }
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
    let events = this.config.events;
    const pivots = Array.from(this.pivots.values()).filter((c) => c.checked);
    const keys = pivots.map((c) => c.id);
    for (const pivot of pivots) {
      if (pivot.sort === ColumnSortDirection.None) {
        continue;
      }
      events = events.sort({
        direction: pivot.sort === ColumnSortDirection.Down ? Direction.Descending : Direction.Ascending,
        expression: v(pivot.id),
      });
    }
    const materialised = await events.materialise(keys, this.rowOffset, this.rowCount);

    const overFetch = 100;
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
    return 'Pivot';
  }

  renderRows(): m.Child {
    const keys = Array.from(this.pivots.values()).filter((c) => c.checked).map((c) => c.id);
    return m('.list-tab-rows-wrapper', {
        style: {
          top: `${ListTab.HEADER_PX + this.rowOffset * ListTab.ROW_HEIGHT_PX}px`
        },
      },
      this.materialised.map((e) => m('.list-tab-row',
        keys.map((k) => m('span.list-tab-cell', String(e[k]))),
      )),
    );
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    const pivots = Array.from(this.pivots.values()).filter((c) => c.checked);
    const aggregations = Array.from(this.aggregations.values()).filter((c) => c.checked);
    return m('.list-tab', {
      style: {
        height: `${ListTab.HEADER_PX + this.count * ListTab.ROW_HEIGHT_PX}px`,
      },
    },
    m('.list-tab-header',
      pivots.map((c) => m('span.list-tab-cell', m(Button, {
        label: c.id,
        compact: true,
        icon: (c.sort === ColumnSortDirection.None) ? undefined : ((c.sort === ColumnSortDirection.Up) ? 'expand_more' : 'expand_less'),
        onclick: () => {
          if (c.sort === ColumnSortDirection.None) {
            c.sort = ColumnSortDirection.Down;
          } else if (c.sort === ColumnSortDirection.Down) {
            c.sort = ColumnSortDirection.Up;
          } else {
            c.sort = ColumnSortDirection.None;
          }
          this.onScroll();
          globals.rafScheduler.scheduleFullRedraw();
        },
      }))),
      aggregations.map((c) => m('span.list-tab-cell', m(Button, {
        label: `${c.aggregation}(${c.id})`,
        compact: true,
        onclick: () => {
          if (c.aggregation === AggregationFunction.Count) {
            c.aggregation = AggregationFunction.Sum;
          } else if (c.aggregation === AggregationFunction.Sum) {
            c.aggregation = AggregationFunction.Min;
          } else if (c.aggregation === AggregationFunction.Min) {
            c.aggregation = AggregationFunction.Max;
          } else {
            c.aggregation = AggregationFunction.Count;
          }
          this.onScroll();
          globals.rafScheduler.scheduleFullRedraw();
        },
      }))),

    ),
    this.renderRows());
  }

  viewTab() {
    return m('.details-panel.event-set-tab',
        m('header.overview.event-set-tab-header',
          m('span', `Pivot (${this.count})`),
          m(MultiSelect, {
            options: Array.from(this.pivots.values()),
            label: 'Pivot',
            icon: 'add',
            popupPosition: PopupPosition.Top,
            onChange: (diffs: MultiSelectDiff[]) => {
              diffs.forEach(({id, checked}) => {
                this.pivots.get(id)!.checked = checked;
              });
              this.onScroll();
              globals.rafScheduler.scheduleFullRedraw();
            },
          }),
          m(MultiSelect, {
            options: Array.from(this.aggregations.values()),
            label: 'Aggregation',
            icon: 'add',
            popupPosition: PopupPosition.Top,
            onChange: (diffs: MultiSelectDiff[]) => {
              diffs.forEach(({id, checked}) => {
                this.aggregations.get(id)!.checked = checked;
              });
              this.onScroll();
              globals.rafScheduler.scheduleFullRedraw();
            },
          }),
        ),
        this.renderTabContents(),
    );
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(CountTab);
bottomTabRegistry.register(KeysTab);
bottomTabRegistry.register(ListTab);
bottomTabRegistry.register(PivotTab);

