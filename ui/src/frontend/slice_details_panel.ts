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
import {Actions} from '../common/actions';
import {translateState} from '../common/thread_state';
import {timeToCode, toNs} from '../common/time';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {copyToClipboard} from './clipboard';
import {globals, SliceDetails, ThreadDesc} from './globals';
import {menuItem, PopupMenuButton} from './popup_menu';
import {scrollToTrackAndTs} from './scroll_helper';
import {ThreadStateSqlId} from './sql_types';
import {Anchor} from './widgets/anchor';
import {Button} from './widgets/button';
import {Inspect, Inspectable} from './widgets/inspect';

interface SliceDetailsTabConfig {
  // Id into |thread_state| sql table.
  readonly id: ThreadStateSqlId;
}

function maybe(value: any, def: any) {
  if (value === undefined) {
    return def;
  } else {
    return value;
  }
}

export class SliceDetailsTab extends BottomTab<SliceDetailsTabConfig> {
  static readonly kind = 'org.perfetto.SliceDetailsTab';

  static create(args: NewBottomTabArgs): SliceDetailsTab {
    return new SliceDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
  }

  getTitle() {
    return 'Current Selection';
  }

  viewTab() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.utid === undefined) return;
    const threadInfo = globals.threads.get(sliceInfo.utid);
    return m(
        'div.details-panel',
        m('header.overview', m('span', 'Slice Details')),
        this.renderSliceDetails(sliceInfo, threadInfo),
    );
  }

  renderTabCanvas(): void {}

  private computeDuration(ts: number, dur: number): string {
    return toNs(dur) === -1 ?
        `${globals.state.traceTime.endSec - ts} (Did not end)` :
        timeToCode(dur);
  }

  private renderSliceDetails(sliceInfo: SliceDetails, threadInfo?: ThreadDesc) {
    if (!threadInfo || sliceInfo.ts === undefined ||
        sliceInfo.dur === undefined) {
      return null;
    } else {
      const source: Inspectable = {
        'Process': `${threadInfo.procName} [${threadInfo.pid}]`,
        'Thread': m(Anchor, {
          text: `${threadInfo.threadName} [${threadInfo.tid}]`,
          icon: 'open_in_new',
          onclick: () => this.goToThread(),
        }),
        'Cmdline': threadInfo.cmdline,
        'Start time': timeToCode(sliceInfo.ts),
        'Duration': this.computeDuration(sliceInfo.ts, sliceInfo.dur),
        'Thread duration': (sliceInfo.threadDur === undefined ||
                            sliceInfo.threadTs === undefined) ?
            undefined :
            this.computeDuration(sliceInfo.threadTs, sliceInfo.threadDur),
        'Prio': sliceInfo.priority,
        'End State': translateState(sliceInfo.endState),
        'Slice ID': maybe(sliceInfo.id, 'Unknown'),
        'User ID': sliceInfo.uid ? String(sliceInfo.uid) : undefined,
        'Package name': sliceInfo.packageName,
        'Version code': sliceInfo.versionCode ? String(sliceInfo.versionCode) :
                                                undefined,
        'Item with context menu': m('', 'Context menu', m(PopupMenuButton, {
                                      icon: 'arrow_drop_down',
                                      items: [
                                        menuItem(
                                            'Copy SQL query',
                                            () => {
                                              copyToClipboard('hello!');
                                            }),
                                      ],
                                    })),
        'Example Array': [
          'Text',
          m(Button, {label: 'Button'}),
        ],
        'Example Dict': {
          'Text': 'Click me!',
          'Anchor': m(Anchor, {text: 'I am an anchor', icon: 'call_made'}),
          'An Image!': m('img', {
            src: `${globals.root}assets/logo-3d.png`,
            width: 200,
            height: 200,
          }),
        },
      };

      return m(Inspect, {source});
    }
  }

  goToThread() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.utid === undefined) return;
    const threadInfo = globals.threads.get(sliceInfo.utid);

    if (sliceInfo.id === undefined || sliceInfo.ts === undefined ||
        sliceInfo.dur === undefined || sliceInfo.cpu === undefined ||
        threadInfo === undefined) {
      return;
    }

    let trackId: string|number|undefined;
    for (const track of Object.values(globals.state.tracks)) {
      if (track.kind === 'ThreadStateTrack' &&
          (track.config as {utid: number}).utid === threadInfo.utid) {
        trackId = track.id;
      }
    }

    if (trackId && sliceInfo.threadStateId) {
      globals.makeSelection(Actions.selectThreadState({
        id: sliceInfo.threadStateId,
        trackId: trackId.toString(),
      }));

      scrollToTrackAndTs(
          trackId, toNs(sliceInfo.ts + globals.state.traceTime.startSec), true);
    }
  }
}

bottomTabRegistry.register(SliceDetailsTab);
