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

import { globals } from './globals';
// import {Actions} from '../common/actions';

export function updateTimeStamp() {
    const ts = globals.frontendLocalState.hoveredTimestamp - globals.state.traceTime.startSec;
    console.info("Syncing video to " + ts);

    const elem = document.getElementById('video_pane') as HTMLVideoElement;
    if (elem != null) {
        elem.currentTime = ts;
        /** elem.onpause = _event => {
          globals.dispatch(Actions.addNote({timestamp: 5.3, color: "blue"}));
          // console.log("test");
        } */
    }
}

/** export function pauseVidTest() {
  const elem = document.getElementById('video_pane') as HTMLVideoElement;if (elem.currentTime > 0 && elem.paused && !elem.ended) {
  if (elem.currentTime > 0 && elem.paused && !elem.ended) {
    console.log("where were you");
  }
}
globals.frontendLocalState.setShowNotePreview(true); */

/** const elem = document.getElementById('video_pane') as HTMLVideoElement;

elem.onpause = (_event) => {
  console.log('OS');
}; */

export class VideoPanel implements m.Component {
    view() {
        const ts = globals.frontendLocalState.hoveredTimestamp - globals.state.traceTime.startSec;
        console.info("Syncing video to " + ts);
        const vid = m('video#video_pane', {
                controls: true,
                width: 320,
                currentTime: ts
            },
            m('source', { src: "/assets/test-video.mp4", type: 'video/mp4' }));

        return vid;
    }
}
