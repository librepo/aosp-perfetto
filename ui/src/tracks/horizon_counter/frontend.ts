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

//import {searchSegment} from '../../base/binary_search';
//import {assertTrue} from '../../base/logging';
import {Actions} from '../../common/actions';
import {TrackState} from '../../common/state';
//import {toNs} from '../../common/time';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {Track} from '../../frontend/track';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';
import {trackRegistry} from '../../frontend/track_registry';

import {
  Config,
  COUNTER_TRACK_KIND,
  Data,
} from './common';

// 0.5 Makes the horizontal lines sharp.
//const MARGIN_TOP = 4.5;
// const RECT_HEIGHT = 30;

class CounterTrack extends Track<Config, Data> {
  static readonly kind = COUNTER_TRACK_KIND;
  static create(trackState: TrackState): CounterTrack {
    return new CounterTrack(trackState);
  }

  //private mouseXpos = 0;
  //private hoveredValue: number|undefined = undefined;
  //private hoveredTs: number|undefined = undefined;
  //private hoveredTsEnd: number|undefined = undefined;

  constructor(trackState: TrackState) {
    super(trackState);
  }

  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    const buttons: Array<m.Vnode<TrackButtonAttrs>> = [];
    buttons.push(m(TrackButton, {
      action: () => {
        if (this.config.scale === 'RELATIVE') {
          this.config.scale = 'DEFAULT';
        } else {
          this.config.scale = 'RELATIVE';
        }
        Actions.updateTrackConfig(
            {id: this.trackState.id, config: this.config});
        globals.rafScheduler.scheduleFullRedraw();
      },
      i: 'show_chart',
      tooltip: (this.config.scale === 'RELATIVE') ? 'Use zero-based scale' :
                                                    'Use relative scale',
      selected: this.config.scale === 'RELATIVE',
    }));
    return buttons;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const data = this.data();

    if (data === undefined) return;  // Can't possibly draw anything.
    if (data.timestamps.length === 0) return;
    assertTrue(data.timestamps.length === data.values.length);
    const length = data.timestamps.length;

    const startX = Math.floor(timeScale.timeToPx(data.timestamps[0]));
    const endX = Math.floor(timeScale.timeToPx(data.timestamps[length-1]));
    const bottomY = RECT_HEIGHT;
    const topY = 0;
    const maxValue = Math.max(data.maximumValue, 0);

    ctx.fillStyle = `hsl(${hue}, 45%, 75%)`;
    ctx.strokeStyle = `hsl(${hue}, 45%, 45%)`;
    ctx.beginPath();
    ctx.moveTo(startX, bottomY);
    for (let i = 0; i < length; i++) {
      const value = data.values[i];
      const timestamp = data.timestamps[i];
      const x = Math.floor(timeScale.timeToPx(startTime));
      const y = (bottomY - topY) * (y / maxValue);
      ctx.lineTo(x, y);
    }
    ctx.lineTo(endPx, lastY);
    ctx.lineTo(endPx, zeroY);
    ctx.closePath();
    ctx.fill();

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
        ctx,
        this.getHeight(),
        timeScale.timeToPx(visibleWindowTime.start),
        timeScale.timeToPx(visibleWindowTime.end),
        timeScale.timeToPx(data.start),
        timeScale.timeToPx(data.end));
  }

  //onMouseMove({x}: {x: number, y: number}) {
  //  const data = this.data();
  //  if (data === undefined) return;
  //  this.mouseXpos = x;
  //  const {timeScale} = globals.frontendLocalState;
  //  const time = timeScale.pxToTime(x);

  //  const [left, right] = searchSegment(data.timestamps, time);
  //  this.hoveredTs = left === -1 ? undefined : data.timestamps[left];
  //  this.hoveredTsEnd = right === -1 ? undefined : data.timestamps[right];
  //  this.hoveredValue = left === -1 ? undefined : data.values[left];
  //}

  //onMouseOut() {
  //  this.hoveredValue = undefined;
  //  this.hoveredTs = undefined;
  //}

  //onMouseClick({x}: {x: number}) {
  //  const data = this.data();
  //  if (data === undefined) return false;
  //  const {timeScale} = globals.frontendLocalState;
  //  const time = timeScale.pxToTime(x);
  //  const [left, right] = searchSegment(data.timestamps, time);
  //  if (left === -1) {
  //    return false;
  //  } else {
  //    const counterId = data.ids[left];
  //    globals.makeSelection(Actions.selectCounter({
  //      leftTs: toNs(data.timestamps[left]),
  //      rightTs: right !== -1 ? toNs(data.timestamps[right]) : -1,
  //      id: counterId
  //    }));
  //    return true;
  //  }
  //}
}

trackRegistry.register(CounterTrack);
