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
<<<<<<< HEAD   (7556aa UI: Added timeline scrubbing and hid all video components)
                     globals.state.traceTime.startSec,
=======
                     globals.state.traceTime.startSec +
                     globals.state.offset,
>>>>>>> BRANCH (fee01c Merge branch 'master' of https://android.googlesource.com/pl)
        onpause: (e: Event) => {
          const elem = e.target as HTMLVideoElement;
          if (globals.state.flagPauseEnabled && !(elem.ended)) {
<<<<<<< HEAD   (7556aa UI: Added timeline scrubbing and hid all video components)
            const timestamp = elem.currentTime + globals.state.traceTime.startSec;
=======
            const timestamp = elem.currentTime +
                              globals.state.traceTime.startSec -
                              globals.state.offset;
>>>>>>> BRANCH (fee01c Merge branch 'master' of https://android.googlesource.com/pl)
            const color = randomColor();
            const isMovie = true;
            globals.dispatch(Actions.addNote({timestamp, color, isMovie}));
<<<<<<< HEAD   (7556aa UI: Added timeline scrubbing and hid all video components)
            elem.currentTime = timestamp - globals.state.traceTime.startSec;
=======
            elem.currentTime = timestamp -
                               globals.state.traceTime.startSec +
                               globals.state.offset;
>>>>>>> BRANCH (fee01c Merge branch 'master' of https://android.googlesource.com/pl)
            globals.frontendLocalState.setVidTimestamp(timestamp);
          }
        },
        onplaying: (e: Event) => {
          const elem = e.target as HTMLVideoElement;
          if (globals.state.scrubbingEnabled) {
            elem.currentTime = globals.frontendLocalState.vidTimestamp -
                               globals.state.traceTime.startSec;
          }
<<<<<<< HEAD   (7556aa UI: Added timeline scrubbing and hid all video components)
=======
        },
        onloadedmetadata: () => {
          const resp = globals.queryResults.get('command') as QueryResponse;
          const traceTs = parseInt(resp.rows[0]['ts'].toString());
          globals.queryResults.delete('command');
          globals.rafScheduler.scheduleFullRedraw();
          globals.dispatch(Actions.deleteQuery({queryId: 'command'}));
          globals.dispatch(Actions.setTraceTs({ts: traceTs}));
>>>>>>> BRANCH (fee01c Merge branch 'master' of https://android.googlesource.com/pl)
        }
      },
      m('source', { src: globals.state.video, type: 'video/mp4' })));
    const vidMessages = [];
<<<<<<< HEAD   (7556aa UI: Added timeline scrubbing and hid all video components)
    const defaultMsg = m('h1', {
      class: 'video-panel-message'
    },
    "You have enabled Perfetto's video components. Press 'View hotkeys' in \
    order to see the commands for the settings below.");
    const pMsg = m('h1', {
      class: 'video-panel-message'
    },
    "You have enabled pause/flag synchronization. Now when you \
    pause the video, a video flag will be drawn at the corresponding point in \
    the trace timeline. Additionally, flagging a point on the trace timeline \
    will add a video flag and change the video's position to that point.");
    const tMsg = m('h1', {
      class: 'video-panel-message'
    },
    "You have enabled timeline scrubbing. Now when you play the \
    video, it will remain paused and allow you to mouse over the trace \
    timeline in order to change its position.");
    const pSetting = "Pause/flag synchronization: ";
    const tSetting = "Timeline scrubbing: ";
    vidMessages.push(defaultMsg);
    vidMessages.push(m('h1', {
      class: 'video-panel-setting'
    },
    "\n Current settings: \n"));
    vidMessages.push(m('hr', {
      color: '#fff'
    }));
    vidMessages.push(
      m('h1', {
        class: 'video-panel-setting'
      },
      globals.state.flagPauseEnabled ?
      pSetting.concat("Enabled") : pSetting.concat("Disabled")));
    vidMessages.push(
      m('h1', {
        class: 'video-panel-setting'
      },
      globals.state.scrubbingEnabled ?
      tSetting.concat("Enabled") : tSetting.concat("Disabled")));
    vidMessages.push(m('hr', {
      color: '#fff'
    }));
    if (globals.state.flagPauseEnabled) {
      vidMessages[0] = pMsg;
    }
    if (globals.state.scrubbingEnabled) {
      vidMessages[0] = tMsg;
    }
=======
    const pSetting = "Pause/flag synchronization: ";
    const tSetting = "Timeline scrubbing: ";
    vidMessages.push(
      (m('h1', { class: 'video-panel-message' }, globals.state.videoMessage)),
      (m('hr', { color: '#fff' })),
      (m('h1', { class: 'video-panel-setting' }, "\n Timestamp: \n")),
      (m('input[type=number][placeholder=Enter timestamp of first frame]', {
        class: 'video-panel-input',
        onchange: (e: Event) => {
          const elem = e.target as HTMLInputElement;
          const vidTs = parseInt(elem.value);
          const ts = (globals.state.traceTs - vidTs) / 1e9;
          globals.dispatch(Actions.setOffset({ts}));
        },
      })),
      (m('hr', { color: '#fff' })),
      (m('h1', { class: 'video-panel-setting' }, "\n Settings: \n")),
      (m('h1', { class: 'video-panel-setting' },
        globals.state.flagPauseEnabled ?
        pSetting.concat("Enabled") : pSetting.concat("Disabled"))),
      (m('h1', { class: 'video-panel-setting' },
        globals.state.scrubbingEnabled ?
        tSetting.concat("Enabled") : tSetting.concat("Disabled"))),
      (m('hr', { color: '#fff' })));
>>>>>>> BRANCH (fee01c Merge branch 'master' of https://android.googlesource.com/pl)
    vidSections.push(vidMessages);
    return m('.video-panel', vidSections);
  }
}
