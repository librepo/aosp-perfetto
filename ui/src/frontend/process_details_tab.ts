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
import {getArgs} from '../controller/args_parser';

import {
  addOrSelectTab,
  BottomTab,
  bottomTabRegistry,
  closeTab,
  NewBottomTabArgs,
} from './bottom_tab';
import {globals} from './globals';
import {Upid} from './sql_types';
import {TabHeader} from './tab_header';
import {cropTextToLength} from './text_utils';
import {
  getProcessInfo,
  getProcessName,
  processDetails,
  ProcessInfo,
} from './thread_and_process_info';
import {Dict, renderDict} from './value';

interface ProcessDetailsTabConfig {
  readonly upid: Upid;
}

const MAX_PROCESS_NAME_LENGTH_FOR_TITLE = 20;

export function openProcessDetailsTab(upid: Upid, params?: {
  focus?: boolean,
}) {
  addOrSelectTab({
    kind: ProcessDetailsTab.kind,
    config: {
      upid,
    },
    tag: `org.perfetto.BottomTabs.ProcessDetailsTab.${upid}`,
    focus: params?.focus,
  });
}

class ProcessDetailsTab extends BottomTab<ProcessDetailsTabConfig> {
  static readonly kind = 'org.perfetto.ProcessDetailsTab';

  process: PendingValue<ProcessInfo> = new PendingValue();
  details: PendingValue<Dict> = new PendingValue();
  args: PendingValue<Dict|undefined> = new PendingValue();

  static create(args: NewBottomTabArgs): ProcessDetailsTab {
    return new ProcessDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    getProcessInfo(this.engine, this.config.upid)
        .then(async (process: ProcessInfo) => {
          this.process.set(process);
          globals.rafScheduler.scheduleFullRedraw();

          this.args.set(
              process.argSetId === undefined ?
                  undefined :
                  await getArgs(this.engine, process.argSetId));
          this.details.set(await processDetails(this.engine, process));
          globals.rafScheduler.scheduleFullRedraw();
        });
  }

  getTitle(): string {
    if (!this.process.loaded()) {
      return `Loading`;
    }
    const process = this.process.get();
    return `${
        cropTextToLength(
            process.name, MAX_PROCESS_NAME_LENGTH_FOR_TITLE)} ${process.pid}`;
  }

  renderTabContents() {
    if (!this.details.loaded() || !this.args.loaded()) {
      return m('h2', 'Loading');
    }
    const args = this.args.get();
    return m(
        'div.details-table-multicolumn',
        m('div.half-width-panel', renderDict(this.details.get())),
        m('div.half-width-panel',
          m('h2', 'Arguments'),
          args ? renderDict(args) : null));
  }

  viewTab(): m.Child {
    return m(
        'div.details-panel',
        m(TabHeader, {
          title: 'Process',
          subtitle: this.process.loaded() ? getProcessName(this.process.get()) :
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

bottomTabRegistry.register(ProcessDetailsTab);
