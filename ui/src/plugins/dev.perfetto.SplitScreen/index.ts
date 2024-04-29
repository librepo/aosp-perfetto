// Copyright (C) 2024 The Android Open Source Project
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

import {
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import {time} from '../../base/time';

/**
 * Opens the trace in 2 side by side windows, with syncronized timeline.
 */
class SplitScreen implements Plugin {
  private _chan?: BroadcastChannel;
  private ctx?: PluginContextTrace;

  private lastReceivedUpdateMillis: number = 0;

  private _lastViewportStart?: time;
  private _lastViewportEnd?: time;
  private _active: boolean = false;

  onActivate(ctx: PluginContext): void {
    ctx.registerCommand({
      id: `dev.perfetto.SplitScreen#CreateSyncSession`,
      name: 'Split screen with timeline sync',
      callback: startNewSplitScreenSession,
    });
    this._active = true;
    this.listenForTimelineUpdates();
  }

  onDeactivate(_: PluginContext) {
    this._active = false;
  }

  async onTraceLoad(ctx: PluginContextTrace) {
    this.ctx = ctx;
  }

  private listenForTimelineUpdates() {
    const match = location.href.match(/sync_channel=sync_(\d+)/);
    if (match) {
      this._chan = new BroadcastChannel(match[1]);
      this._chan.onmessage = this.onmessage.bind(this);
      this.onPeriodicTimer();
    }
  }

  private onPeriodicTimer() {
    const viewport = this.ctx?.timeline.viewport;
    if (
      viewport &&
      (viewport.start !== this._lastViewportStart ||
        viewport.end !== this._lastViewportEnd) &&
      Date.now() - this.lastReceivedUpdateMillis > 1_000
    ) {
      this.sendTimeSyncMessage(viewport.start, viewport.end);
      this._lastViewportEnd = viewport.end;
      this._lastViewportStart = viewport.start;
    }
    if (this._active) {
      requestAnimationFrame(this.onPeriodicTimer.bind(this));
    }
  }

  private onmessage(msg: MessageEvent) {
    if (!('perfetto_sync' in msg.data)) return;
    const sync = (msg.data as SyncMessage).perfetto_sync;
    switch (sync.cmd) {
      case 'SET_TIME': {
        const viewport = this.ctx?.timeline.viewport;
        if (viewport?.start !== sync.start || viewport?.end !== sync.end) {
          this.lastReceivedUpdateMillis = Date.now();
          this.ctx?.timeline.setViewportTime(sync.start, sync.end);
        }
      }
    }
  }

  private sendTimeSyncMessage(start: time, end: time) {
    this._chan?.postMessage({
      perfetto_sync: {
        cmd: 'SET_TIME',
        start: start,
        end: end,
      },
    } as SyncMessage);
  }
}

interface MsgSetTime {
  cmd: 'SET_TIME';
  start: time;
  end: time;
}

interface SyncMessage {
  perfetto_sync: MsgSetTime;
}

function startNewSplitScreenSession() {
  const url = new URL(location.href);
  url.hash += `&sync_channel=sync_${Date.now()}`;
  const halfW = Math.floor(screen.width / 2);
  const commonParams = `status=no,location=no,toolbar=no,menubar=no,height=${screen.height},width=${halfW}`;
  const w1 = window.open(url, 'trace1', `top=0,left=0,${commonParams}`);
  const w2 = window.open(url, 'trace2', `top=0,left=${halfW},${commonParams}`);
  if (!w1 || !w2) {
    throw new Error('Popups disabled, please enable popups');
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.SplitScreen',
  plugin: SplitScreen,
};
