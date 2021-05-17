// Copyright (C) 2021 The Android Open Source Project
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

import {timeToString} from '../../common/time';
import {TRACK_SHELL_WIDTH} from '../css_constants';
import {globals} from '../globals';

export abstract class TimeStrategy {
  fillOffsetTime(ctx: CanvasRenderingContext2D): void {
    const traceStart = globals.state.traceTime.startSec;
    const windowStart = globals.frontendLocalState.visibleWindowTime.start;
    const offsetTime = timeToString(windowStart - traceStart);
    ctx.fillText(offsetTime, TRACK_SHELL_WIDTH - 6, 11);
  }

  abstract fillTraceStartTime(ctx: CanvasRenderingContext2D): void;

  abstract fillAxisTime(time: number, ctx: CanvasRenderingContext2D, x: number):
      void;
}
