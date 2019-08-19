/*
 * Copyright 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

import {search, searchEq} from '../../base/binary_search';
import {assertTrue} from '../../base/logging';
import {Actions} from '../../common/actions';
import {cropText, drawDoubleHeadedArrow} from '../../common/canvas_utils';
import {TrackState} from '../../common/state';
import {timeToString} from '../../common/time';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {colorForThread, hueForGpuCtx} from '../../frontend/colorizer';
import {globals} from '../../frontend/globals';
import {Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

import {
  Config,
  Data,
  GPU_SCHED_TRACK_KIND,
  SliceData,
  SummaryData
} from './common';

class GpuSchedTrack extends Track<Config, Data> {
  static readonly kind = GPU_SCHED_TRACK_KIND;
  static create(trackState: TrackState): GpuSchedTrack {
    return new GpuSchedTrack(trackState);
  }

  constructor(trackState: TrackState) {
    super(trackState);
    this.hue = hueForGpuCtx(this.config.ctxId);
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {

  }

  onMouseMove({x, y}: {x: number, y: number}) {

  }

  onMouseOut() {

  }

  onMouseClick({x}: {x: number}) {

  }
}

trackRegistry.register(GpuSchedTrack);
