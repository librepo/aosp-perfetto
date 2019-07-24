// Copyright (C) 2019 The Android Open Source Project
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

import {globals} from './globals';
import {Actions} from '../common/actions';
import {randomColor} from './colorizer';
import {QueryResponse} from '../common/queries';

export class VideoPanel implements m.ClassComponent {
  view() {
    const vidSections = [];
    vidSections.push(
      m('video', {
        class: 'video-panel',
        controls: true,
        width: 320,
        currentTime: globals.frontendLocalState.vidTimestamp -
                     globals.state.traceTime.startSec +
                     globals.state.offset,
        onpause: (e: Event) => {
          const elem = e.target as HTMLVideoElement;
          if (globals.state.flagPauseEnabled && !(elem.ended)) {
            const timestamp = elem.currentTime +
                              globals.state.traceTime.startSec -
                              globals.state.offset;
            const color = randomColor();
            const isMovie = true;
            globals.dispatch(Actions.addNote({timestamp, color, isMovie}));
            elem.currentTime = timestamp -
                               globals.state.traceTime.startSec +
                               globals.state.offset;
            globals.frontendLocalState.setVidTimestamp(timestamp);
          }
        },
        onplaying: (e: Event) => {
          const elem = e.target as HTMLVideoElement;
          if (globals.state.scrubbingEnabled) {
            elem.currentTime = globals.frontendLocalState.vidTimestamp -
                               globals.state.traceTime.startSec;
          }
        },
      },
      m('source', { src: globals.state.video, type: 'video/mp4' })));
    const vidMessages = [];
    const pSetting = "Pause/flag synchronization: ";
    const tSetting = "Timeline scrubbing: ";
    vidMessages.push(
      (m('h1', { class: 'video-panel-message' }, globals.state.videoMessage)),
      (m('h1', { class: 'video-panel-setting' }, "\n Current settings: \n")),
      (m('hr', { color: '#fff' })),
      (m('h1', { class: 'video-panel-setting' },
        globals.state.flagPauseEnabled ?
        pSetting.concat("Enabled") : pSetting.concat("Disabled"))),
      (m('h1', { class: 'video-panel-setting' },
        globals.state.scrubbingEnabled ?
        tSetting.concat("Enabled") : tSetting.concat("Disabled"))),
      (m('hr', { color: '#fff' })),
      (m('input[type=number]', {
        onchange: (e: Event) => {
          const elem = e.target as HTMLInputElement;
          globals.dispatch(Actions.executeQuery({
            engineId: '0', queryId: 'command',
            query: "select ts from process left join sched where \
                    name = 'screenrecord' limit 1"}));
          const resp = globals.queryResults.get('command') as QueryResponse;
          const traceTs = parseInt(resp.rows[0]['ts'].toString());
          globals.queryResults.delete('command');
          globals.rafScheduler.scheduleFullRedraw();
          globals.dispatch(Actions.deleteQuery({queryId: 'command'}));
          globals.dispatch(Actions.setTraceTs({ts: traceTs}));
          const vidTs = parseInt(elem.value);
          const ts = (globals.state.traceTs - vidTs) / 1e9;
          // globals.dispatch(Actions.setOffset({ts}));
          console.log(ts);
          // console.log(vidTs);
          // console.log(parseInt(resp.rows[0]['ts'].toString()));
        }
      })));
    vidSections.push(vidMessages);
    return m('.video-panel', vidSections);
  }
}
