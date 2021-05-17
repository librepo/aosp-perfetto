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
import {globals} from '../globals';

import {TimeStrategy} from './time_strategy';

export class RelativeToStartStrategy extends TimeStrategy {
  fillAxisTime(time: number, ctx: CanvasRenderingContext2D, x: number): void {
    const windowStart = globals.frontendLocalState.visibleWindowTime.start;
    ctx.fillText('+' + timeToString(time - windowStart), x + 5, 10);
  }


  fillTraceStartTime(ctx: CanvasRenderingContext2D): void {
    const startTime = timeToString(globals.state.traceTime.startSec);
    ctx.fillText(startTime + ' +', 6, 11);
  }
}
