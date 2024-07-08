// Copyright (C) 2018 The Android Open Source Project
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

import {duration, time} from '../base/time';
import {HighPrecisionTime} from '../base/high_precision_time';
import {HighPrecisionTimeSpan} from '../base/high_precision_time_span';

export class TimeScale {
  readonly timespan: HighPrecisionTimeSpan;
  readonly pxSpan: PxSpan;
  private nanosPerPx = 0;

  constructor(timespan: HighPrecisionTimeSpan, pxSpan: PxSpan) {
    this.pxSpan = pxSpan;
    this.timespan = timespan;
    if (timespan.duration <= 0 || pxSpan.delta <= 0) {
      this.nanosPerPx = 1;
    } else {
      this.nanosPerPx = timespan.duration / pxSpan.delta;
    }
  }

  timeToPx(ts: time): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    const timeOffset =
      Number(ts - this.timespan.start.integralPart) -
      this.timespan.start.fractionalPart;
    return this.pxSpan.start + timeOffset / this.nanosPerPx;
  }

  hpTimeToPx(time: HighPrecisionTime): number {
    const timeOffsetNanos = time.sub(this.timespan.start).toNumber();
    return this.pxSpan.start + timeOffsetNanos / this.nanosPerPx;
  }

  // Convert pixels to a high precision time object, which can be futher
  // converted to other time formats.
  pxToHpTime(px: number): HighPrecisionTime {
    const offsetNanos = (px - this.pxSpan.start) * this.nanosPerPx;
    return this.timespan.start.addNumber(offsetNanos);
  }

  durationToPx(dur: duration): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    return Number(dur) / this.nanosPerPx;
  }

  pxDeltaToDuration(pxDelta: number): number {
    return pxDelta * this.nanosPerPx;
  }
}

export class PxSpan {
  static readonly ZERO = new PxSpan(0, 0);

  readonly start: number;
  readonly end: number;

  constructor(start: number, end: number) {
    this.start = start;
    this.end = end;
  }

  get delta(): number {
    return this.end - this.start;
  }
}
