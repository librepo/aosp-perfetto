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

import {
  createStore,
  MetricVisualisation,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
  Store,
  TrackRef,
} from '../../public';

interface State {
  foo: string;
}

class GoogleCamera implements Plugin {
  private store: Store<State> = createStore({foo: 'foo'});

  private ctx!: PluginContextTrace;

  onActivate(ctx: PluginContext): void {
    ctx.registerCommand({
      id: 'dev.perfetto.ExampleSimpleCommand#LogHelloPlugin',
      name: 'Log "Hello, plugin!"',
      callback: () => console.log('Hello, plugin!'),
    });
  }

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    this.ctx = ctx;

    // This is an example of how to access the pluginArgs pushed by the
    // postMessage when deep-linking to the UI.
    if (ctx.openerPluginArgs !== undefined) {
      console.log(`Postmessage args for ${ctx.pluginId}`, ctx.openerPluginArgs);
    }

    ctx.registerCommand({
      id: 'GoogleCamera#loadGCAStartupView',
      name: 'Load GCA Startup View',
      callback: async () => {
        this.loadGCAStartupView();
      },
    });

    ctx.registerCommand({
      id: 'GoogleCamera#PinTracks',
      name: 'Pin tracks',
      callback: async (trackNames) => {
        if (trackNames == undefined) {
          trackNames = prompt(
            'List of additional track names that you would like to pin separated by commas',
            '',
          );
        }
        const trackNameList = trackNames.split(',').map(function (
          item: string,
        ) {
          return item.trim();
        });
        this.pinTracks(trackNameList);
      },
    });
  }

  async onTraceUnload(_: PluginContextTrace): Promise<void> {
    this.store[Symbol.dispose]();
  }

  onDeactivate(_: PluginContext): void {
    //
  }

  metricVisualisations(_: PluginContextTrace): MetricVisualisation[] {
    return [];
  }

  private loadGCAStartupView() {
    const startupRelatedTracks = [
      'id.GoogleCamera ',
      'FirstPreviewFrame',
      'ShutterButtonEnabled',
    ];
    this.pinTracks(startupRelatedTracks);
  }

  private pinTracks(trackNames: string[]) {
    const tracks: TrackRef[] = this.ctx.timeline.tracks;
    trackNames.forEach((trackName) => {
      const desiredTracks = tracks.filter((track) => {
        return track.title.match(trackName);
      });
      if (desiredTracks.length == 0) {
        console.log('Track: ' + trackName + ' not found.');
      }
      desiredTracks.forEach((desiredTrack) => {
        this.ctx.timeline.pinTrack(desiredTrack.key!);
      });
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'GoogleCamera',
  plugin: GoogleCamera,
};
