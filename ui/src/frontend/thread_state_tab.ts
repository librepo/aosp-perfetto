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

import {fromNs, timeToCode} from '../common/time';

import {Anchor} from './anchor';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {copyToClipboard} from './clipboard';
import {globals} from './globals';
import {
  SchedSqlId,
  ThreadStateSqlId,
  toTraceTime,
  TPTimestamp,
} from './sql_types';
import {
  getProcessName,
  getThreadName,
  ThreadInfo,
} from './thread_and_process_info';
import {getThreadState, goToSchedSlice, ThreadState} from './thread_state';
import {MenuItem} from './widgets/menu';
import {PopupMenu2} from './widgets/popup_menu_2';
import {Tree, TreeNode} from './widgets/tree';

interface ThreadStateTabConfig {
  // Id into |thread_state| sql table.
  readonly id: ThreadStateSqlId;
}

interface TimestampAttrs {
  ts: TPTimestamp;
}

// Displays a timestamp in a standardized format.

const Timestamp = {
  view({attrs: {ts}}: m.Vnode<TimestampAttrs, {}>) {
    return timeToCode(toTraceTime(ts));
  },
};

interface DurationAttrs {
  dur: number;
}

// Displays a duration in a standardized format.
const Duration = {
  view({attrs: {dur}}: m.Vnode<DurationAttrs, {}>) {
    return timeToCode(fromNs(dur));
  },
};

interface SqlIdAttrs {
  tableName: string;
  id: number;
}

// Displays a copyable SQL row reference.
const SqlId = {
  view({attrs: {tableName, id}}: m.Vnode<SqlIdAttrs, {}>) {
    return m(TreeNode, {
      left:
          m(PopupMenu2,
            {trigger: m(Anchor, {text: 'SQL ID', icon: 'unfold_more'})},
            m(MenuItem, {
              label: 'Copy SQL query',
              icon: 'content_copy',
              onclick: () => {
                copyToClipboard(`select * from thread_state where id=${id}`);
              },
            })),
      right: `${tableName}[${id}]`,
    });
  },
};


export class ThreadStateTab extends BottomTab<ThreadStateTabConfig> {
  static readonly kind = 'org.perfetto.ThreadStateTab';

  state?: ThreadState;
  loaded: boolean = false;

  static create(args: NewBottomTabArgs): ThreadStateTab {
    return new ThreadStateTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    getThreadState(this.engine, this.config.id).then((state?: ThreadState) => {
      this.loaded = true;
      this.state = state;
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  getTitle() {
    // TODO(altimin): Support dynamic titles here.
    return 'Current Selection';
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    if (!this.state) {
      return m('h2', `Thread state ${this.config.id} does not exist`);
    }

    const state = this.state;
    const process = state?.thread?.process;
    const thread = state?.thread;
    return m(
        Tree,
        {className: 'pf-details-table'},
        m(TreeNode, {left: 'Start time', right: m(Timestamp, {ts: state.ts})}),
        m(TreeNode, {left: 'Duration', right: m(Duration, {dur: state.dur})}),
        m(TreeNode, {
          left: 'State',
          right: this.renderState(
              state.state, state.cpu, state.schedSqlId, state.ts),
        }),
        state.blockedFunction &&
            m(TreeNode,
              {left: 'Blocked function', right: state.blockedFunction}),
        m(TreeNode, {
          left: 'Process',
          right: process ? getProcessName(process) : 'Unknown',
        }),
        m(TreeNode,
          {left: 'Thread', right: thread ? getThreadName(thread) : 'Unknown'}),
        state.wakerThread && this.renderWakerThread(state.wakerThread),
        m(SqlId, {tableName: 'thread_state', id: state.threadStateSqlId}),
    );
  }

  private renderWakerThread(wakerThread: ThreadInfo) {
    const process = wakerThread.process;
    return m(
        TreeNode,
        {left: 'Waker'},
        m(TreeNode, {
          left: 'Process',
          right: process ? getProcessName(process) : undefined,
        }),
        m(TreeNode, {left: 'Thread', right: getThreadName(wakerThread)}),
    );
  }

  private renderState(
      state: string, cpu: number|undefined, id: SchedSqlId|undefined,
      ts: TPTimestamp): m.Child {
    if (!state) {
      return null;
    }
    if (id === undefined || cpu === undefined) {
      return state;
    }
    return m(Anchor, {
      text: `${state} on CPU ${cpu}`,
      onclick: () => {
        goToSchedSlice(cpu, id, ts);
      },
      icon: 'open_in_new',
      title: 'Go to CPU slice',
    });
  }

  viewTab() {
    // TODO(altimin): Create a reusable component for showing the header and
    // differentiate between "Current Selection" and "Pinned" views.
    return m(
        'div.details-panel',
        m('header.overview', m('span', 'Thread State')),
        this.renderTabContents());
  }

  renderTabCanvas(): void {}
}


bottomTabRegistry.register(ThreadStateTab);
