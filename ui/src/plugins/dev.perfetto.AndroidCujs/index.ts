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

import {Trace} from '../../public/trace';
import {PerfettoPlugin} from '../../public/plugin';
import {PLUGIN_ID} from './pluginId';
import {trackHandlers, CujActions} from './cujActions';

let initialActions: string[];

function getInitialActionsFromHash(): string[] {
  const hashVal = location.hash;
  const regex = new RegExp(`${PLUGIN_ID}:actions=(.*)`);
  const match = hashVal.match(regex);
  if (match === null) {
    return [];
  }
  const capturedString = match[1];
  let metricList: string[] = [];
  if (capturedString.includes('--')) {
    metricList = capturedString.split('--');
  } else {
    metricList = [capturedString];
  }
  return metricList.map((metric) => decodeURIComponent(metric));
}

export default class implements PerfettoPlugin {
  static readonly id = PLUGIN_ID;

  static onActivate(): void {
    initialActions = getInitialActionsFromHash();
  }

  async onTraceLoad(ctx: Trace): Promise<void> {
    ctx.commands.registerCommand({
      id: 'dev.perfetto.AndroidCujs#PinJankCUJs',
      name: 'Add track: Android jank CUJs',
      callback: () => {
        trackHandlers[CujActions.PinJank](ctx);
      },
    });

    ctx.commands.registerCommand({
      id: 'dev.perfetto.AndroidCujs#ListJankCUJs',
      name: 'Run query: Android jank CUJs',
      callback: () => {
        trackHandlers[CujActions.QueryJank](ctx);
      },
    });

    ctx.commands.registerCommand({
      id: 'dev.perfetto.AndroidCujs#PinLatencyCUJs',
      name: 'Add track: Android latency CUJs',
      callback: () => {
        trackHandlers[CujActions.PinLatency](ctx);
      },
    });

    ctx.commands.registerCommand({
      id: 'dev.perfetto.AndroidCujs#ListLatencyCUJs',
      name: 'Run query: Android Latency CUJs',
      callback: () =>
        trackHandlers[CujActions.QueryLatency](ctx),
    });

    ctx.commands.registerCommand({
      id: 'dev.perfetto.AndroidCujs#PinBlockingCalls',
      name: 'Add track: Android Blocking calls during CUJs',
      callback: () => {
        trackHandlers[CujActions.PinBlocking](ctx);
      },
    });

    if (initialActions.length !== 0) {
      for (const track of initialActions) {
        const cujAction = CujActions[track as keyof typeof CujActions];
        if (cujAction !== undefined) {
          trackHandlers[cujAction](ctx);
        }
      }
    }
  }
}
