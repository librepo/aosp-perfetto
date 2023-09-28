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

import { Time } from '../../base/time';
import { Actions } from '../../common/actions';
import { globals } from '../../frontend/globals';
import {
  Plugin,
  PluginContext,
  PluginInfo,
} from '../../public';

const PLUGIN_ID = 'dev.perfetto.TwoTracesSplitScreen';

interface MsgSetTime {
  cmd: 'SET_TIME';
  start: bigint;
  end: bigint;
  resolution: bigint;
  lastUpdate: number;
};

type SyncMessages = MsgSetTime;

interface SyncMessage {
  perfetto_sync: SyncMessages;
}

function startNewSplitScreenSession() {
  const url = new URL(location.href);
  url.hash = `#!/?sync_channel=sync_${Date.now()}`;
  const halfH = `${~~(screen.height/2)}`;
  const w1 = window.open(url, 'trace1', `top=0,left=0,width=${screen.width},height=${halfH},status=no,location=no,toolbar=no,menubar=no`);
  const w2 = window.open(url, 'trace2', `top=${halfH},left=0,width=${screen.width},height=${halfH},status=no,location=no,toolbar=no,menubar=no`);
  if (!w1 || !w2) {
    throw new Error('Popups disabled, please enable popups');
  }
}


class TwoTracesSplitScreen implements Plugin {
  private _chan ?: BroadcastChannel;

  onActivate(ctx: PluginContext): void {
    ctx.addCommand({
      id: `${PLUGIN_ID}#CreateSyncSession`,
      name: 'New split-screen trace sync session',
      callback: startNewSplitScreenSession,
    });

    const match = location.href.match(/sync_channel=sync_(\d+)/);
    if (match) {
      this._chan = new BroadcastChannel(match[1]);
      this._chan.onmessage = this.onmessage.bind(this);
      // if (window.name === 'trace1') {
        setInterval(this.onPeriodicTimer.bind(this), 1000);
      // }
    }
  }

  private onPeriodicTimer() {
    console.log('tick');
    const viz = globals.state.frontendLocalState.visibleState;
    this.sendMessage({
      cmd: 'SET_TIME',
      start: viz.start,
      end: viz.end,
      resolution: viz.resolution,
      lastUpdate: viz.lastUpdate,
    });
  }

  private onmessage(msg: MessageEvent) {
    if (!('perfetto_sync' in msg.data)) return;
    const sm = (msg.data as SyncMessage).perfetto_sync;
    console.log(sm);
    switch (sm.cmd) {
      case 'SET_TIME':
        globals.dispatch(Actions.setVisibleTraceTime({
          start: Time.fromRaw(sm.start),
          end: Time.fromRaw(sm.end),
          resolution: sm.resolution,
          lastUpdate: sm.lastUpdate,
        }));
    }
  }

  private sendMessage(msg: SyncMessages) {
    if (!this._chan) return;
    this._chan.postMessage({
      perfetto_sync: msg,
    } as SyncMessage);
  }
}

export const plugin: PluginInfo = {
  pluginId: PLUGIN_ID,
  plugin: TwoTracesSplitScreen,
};
