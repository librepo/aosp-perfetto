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

// TODO (kodiobika): There seems to be a noticeable delay between pausing the
// video and creating the respective flag; going to try and find a way to
// close this gap

export class VideoPanel implements m.Component {
    view() {
      // Video seems to be slightly ahead of trace
      const offset = -0.2654;
      const ts = globals.frontendLocalState.vidTimestamp -
                 globals.state.traceTime.startSec + offset;
      const vid = m('video#video_pane', {
        controls: true,
        width: 320,
        currentTime: ts,
        onpause: (e: Event) => {
          let elem = e.target as HTMLVideoElement;
          if (globals.state.flagPauseEnabled && !(elem.ended)) {
            let timestamp = elem.currentTime + globals.state.traceTime.startSec;
            const color = randomColor();
            globals.dispatch(
              Actions.addNote({timestamp, color, isMovie: true}));
          }
        },
      },
      m('source', { src: globals.state.video, type: 'video/mp4' }));
      return vid;
    }
}
