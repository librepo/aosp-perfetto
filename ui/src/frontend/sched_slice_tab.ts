// Copyright (C) 2019 The Android Open Source Project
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
import {fromNs, timeToCode} from '../common/time';
import {
  argsArray,
  ArgsDict,
  argsDict,
  ArgValue,
  maybeValue,
  renderArgs,
  value,
} from './args';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';
import {menuItem} from './popup_menu';
import {
  getSchedSlice,
  SchedSlice,
  schedSliceInfoToArgs,
  schedSliceInfoToSchedSlice,
} from './sched_slice';
import {SchedSqlId, TPTimestamp} from './sql_types';
import {getProcessName, getThreadName, goToSchedSlice} from './thread_state';

interface SchedSliceTabConfig {
  id: SchedSqlId;
}

export class SchedSliceTab extends BottomTab<SchedSliceTabConfig> {
  static readonly kind = 'org.perfetto.SchedSliceTab';

  sched?: SchedSlice;

  static create(args: NewBottomTabArgs): SchedSliceTab {
    return new SchedSliceTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    getSchedSlice(this.engine, this.config.id).then((sched?: SchedSlice) => {
      this.sched = sched;
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  getTitle() {
    // TODO(altimin): Support dynamic titles here.
    return 'Current Selection';
  }

  private renderSchedulingLatency(): m.Child {
    if (!this.sched) return null;
    const waker = this.sched.waker;
    if (!waker) return;
    const wakeupTs = assertExists(this.sched.wakeupTs);
    const args: {[name: string]: ArgValue|null} = {};
    args['Wakeup'] = value(
        `${
            timeToCode(
                fromNs(wakeupTs) -
                globals.state.traceTime.startSec)} on CPU ${waker.cpu}`,
        {
          contextMenu: [
            menuItem(
                'Show callchain',
                () => {
                  assertExists(globals.bottomTabList).addTab({
                    kind: WakeupCallchainTab.kind,
                    config: {
                      id: this.config.id,
                    },
                  });
                }),
          ],
          rightButton: {
            action: () => {
              goToSchedSlice(waker.cpu, waker.schedSqlId, waker.ts);
            },
          },
        });
    args['Process'] = maybeValue(getProcessName(waker.thread?.process));
    args['Thread'] = maybeValue(getThreadName(waker.thread));
    args['Scheduling latency'] =
        value(`${timeToCode(fromNs(this.sched.ts - wakeupTs))}`);
    return m('div', m('h2', 'Scheduling Latency'), renderArgs(argsDict(args)));
  }

  private renderPrevious(): m.Child {
    if (!this.sched) return null;
    const previous = this.sched.previous;
    if (!previous) return null;
    const args: {[name: string]: ArgValue|null} = {};
    args['CPU'] = value(`${previous.cpu}`, {
      contextMenu: [
        menuItem(
            'Show callchain',
            () => {
              assertExists(globals.bottomTabList).addTab({
                kind: WakeupCallchainTab.kind,
                config: {
                  id: this.config.id,
                },
              });
            }),
      ],
      rightButton: {
        action: () => {
          goToSchedSlice(previous.cpu, previous.schedSqlId, previous.ts);
        },
      },
    });
    args['Delay'] = value(
        `${timeToCode(fromNs(this.sched.ts - (previous.ts + previous.dur)))}`);

    return m('div', m('h2', 'Previous slice'), renderArgs(argsDict(args)));
  }

  viewTab() {
    if (!this.sched) {
      return m('h2', 'Loading');
    }
    return m(
        '.details-table-multicolumn',
        m('.half-width-panel', renderArgs(schedSliceInfoToArgs(this.sched))),
        m('.half-width-panel',
          this.renderSchedulingLatency(),
          this.renderPrevious()),
    );
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(SchedSliceTab);

interface WakeupCallchainTabConfig {
  id: SchedSqlId;
}
export class WakeupCallchainTab extends BottomTab<WakeupCallchainTabConfig> {
  static readonly kind = 'org.perfetto.WakeupCallchainTab';

  args?: ArgsDict;

  static create(args: NewBottomTabArgs): WakeupCallchainTab {
    return new WakeupCallchainTab(args);
  }

  async getCallchain(): Promise<ArgsDict> {
    const args: (ArgValue|null)[] = [];

    let sched: SchedSlice|undefined =
        await getSchedSlice(this.engine, this.config.id);

    let ts: TPTimestamp = (sched.ts + sched.dur) as TPTimestamp;

    while (sched) {
      console.log(`sched_id = ${sched.schedSqlId}`);
      const threadName = getThreadName(sched.thread);
      const processName = getProcessName(sched.thread?.process);
      const dur = timeToCode(fromNs(ts - sched.ts));
      args.push(value(
          `${threadName} ${processName} running on CPU ${sched.cpu} for ${dur}`,
          {
            rightButton: {
              action: ((s: SchedSlice) => {
                return () => {
                  goToSchedSlice(s.cpu, s.schedSqlId, s.ts);
                };
              })(sched),
            },
          }));
      if (sched.waker) {
        const delay =
            timeToCode(fromNs(sched.ts - assertExists(sched.wakeupTs)));
        args.push(value(`Scheduling latency: ${delay}`));
        sched = await schedSliceInfoToSchedSlice(this.engine, sched.waker);
        ts = assertExists(sched.wakeupTs);
      } else if (sched.previous) {
        const delay = timeToCode(
            fromNs(sched.ts - (sched.previous.ts + sched.previous.dur)));
        args.push(value(`Delay: ${delay}`));
        ts = (sched.previous.ts + sched.previous.dur) as TPTimestamp;
        sched = await schedSliceInfoToSchedSlice(this.engine, sched.previous);
      } else {
        sched = undefined;
      }

      if (args.length > 20) {
        if (sched) {
          args.push(value('...'));
        }
        break;
      }
    }

    return argsDict({
      'Callchain': argsArray(args),
    });
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.getCallchain().then((args: ArgsDict) => {
      this.args = args;
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  renderTabCanvas() {}

  viewTab(): m.Children {
    if (!this.args) return m('h2', 'Loading');
    return renderArgs(this.args);
  }

  getTitle(): string {
    return `Wakeup callchain [${this.config.id}]`;
  }
}
bottomTabRegistry.register(WakeupCallchainTab);
