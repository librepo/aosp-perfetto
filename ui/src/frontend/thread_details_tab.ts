// Copyright (C) 2023 The Android Open Source Project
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

import {PendingValue} from '../base/pending_value';

import {
  addOrSelectTab,
  BottomTab,
  bottomTabRegistry,
  closeTab,
  NewBottomTabArgs,
} from './bottom_tab';
import {globals} from './globals';
import {Utid} from './sql_types';
import {TabHeader} from './tab_header';
import {cropTextToLength} from './text_utils';
import {
  getThreadInfo,
  getThreadName,
  threadDetails,
  ThreadInfo,
} from './thread_and_process_info';
import {renderDict} from './value';

interface ThreadDetailsTabConfig {
  readonly utid: Utid;
}

const MAX_THREAD_NAME_LENGTH_FOR_TITLE = 20;

export function openThreadDetailsTab(utid: Utid, params?: {
  focus?: boolean,
}) {
  addOrSelectTab({
    kind: ThreadDetailsTab.kind,
    config: {
      utid,
    },
    tag: `org.perfetto.BottomTabs.ThreadDetailsTab.${utid}`,
    focus: params?.focus,
  });
}

class ThreadDetailsTab extends BottomTab<ThreadDetailsTabConfig> {
  static readonly kind = 'org.perfetto.ThreadDetailsTab';

  thread: PendingValue<ThreadInfo> = new PendingValue();

  static create(args: NewBottomTabArgs): ThreadDetailsTab {
    return new ThreadDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    getThreadInfo(this.engine, this.config.utid).then((thread) => {
      this.thread.set(thread);
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  getTitle(): string {
    if (!this.thread.loaded()) {
      return `Loading`;
    }
    const thread = this.thread.get();
    return `${
        cropTextToLength(
            thread.name, MAX_THREAD_NAME_LENGTH_FOR_TITLE)} ${thread.tid}`;
  }

  renderTabContents() {
    if (!this.thread.loaded()) {
      return m('h2', 'Loading');
    }
    return renderDict(threadDetails(this.thread.get()));
  }

  viewTab(): m.Child {
    return m(
        'div.details-panel',
        m(TabHeader, {
          title: 'Thread',
          subtitle: this.thread.loaded() ? getThreadName(this.thread.get()) :
                                           undefined,
          buttons: [{
            label: 'Close',
            onclick: () => closeTab(this.uuid),
          }],
        }),
        this.renderTabContents());
  }

  renderTabCanvas() {}
}

bottomTabRegistry.register(ThreadDetailsTab);
