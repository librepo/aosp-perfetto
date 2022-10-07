// Copyright (C) 2022 The Android Open Source Project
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

const QUERY_HISTORY_KEY = 'queryHistory';

export class QueryHistoryComponent implements m.ClassComponent {
  view(): m.Child {
    return m(
        '.query-history',
        m('header.overview', 'Query history'),
        queryHistoryStorage.items.map(
            (item) => m(HistoryItemComponent, {query: item})));
  }
}

export interface HistoryItemComponentAttrs {
  query: string;
}

export class HistoryItemComponent implements
    m.ClassComponent<HistoryItemComponentAttrs> {
  view(vnode: m.Vnode<HistoryItemComponentAttrs>): m.Child {
    const query = vnode.attrs.query;
    return m(
        '.history-item',
        m(
            '.history-item-buttons',
            m('button',
              {
                onclick: () => {
                  globals.dispatch(Actions.executeQuery(
                      {queryId: 'analyze-page-query', query}));
                },
              },
              m('i.material-icons', 'play_arrow')),
            m('button',
              {
                onclick: () => {
                  queryHistoryStorage.remove(query);
                  globals.rafScheduler.scheduleFullRedraw();
                },
              },
              m('i.material-icons', 'delete')),
            ),
        m('pre', query));
  }
}

class HistoryStorage {
  items: string[] = [];
  maxItems = 10;

  constructor() {
    this.items = this.load();
  }

  saveQuery(query: string) {
    if (this.items.indexOf(query) !== -1) {
      // Query is already in the history, no need to save
      return;
    }

    if (this.items.length === this.maxItems) {
      this.items = this.items.slice(1);
    }

    this.items.push(query);
    this.save();
  }

  remove(query: string) {
    const index = this.items.indexOf(query);
    if (index !== -1) {
      this.items.splice(index, 1);
    }
  }

  private load(): string[] {
    const value = window.localStorage.getItem(QUERY_HISTORY_KEY);
    if (value === null) {
      return [];
    }

    const parsed = JSON.parse(value);
    const result = [];
    if (Array.isArray(parsed)) {
      for (const item of parsed) {
        if (typeof item === 'string') {
          result.push(item);
        }
      }
    }

    return result;
  }

  private save() {
    window.localStorage.setItem(QUERY_HISTORY_KEY, JSON.stringify(this.items));
  }
}

export const queryHistoryStorage = new HistoryStorage();
