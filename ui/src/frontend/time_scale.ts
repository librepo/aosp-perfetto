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

import {Duration, duration, Span, time} from '../base/time';
import {
  HighPrecisionTime, TimeWindow,
} from '../common/high_precision_time';

export class TimeScale {
  private _start: HighPrecisionTime;
  readonly pxSpan: PxSpan;
  private _timeUnitsPerPx: number;

  static fromTimeSpan(span: Span<time, duration>, pxSpan: PxSpan) {
    const start = new HighPrecisionTime(span.start);
    const duration = Duration.toNumber(span.duration);
    const window = new TimeWindow(start, duration);
    return new TimeScale(window, pxSpan);
  }

  constructor(window: TimeWindow, pxSpan: PxSpan) {
    this.pxSpan = pxSpan;
    this._start = window.start;
    if (window.duration <= 0 || pxSpan.delta <= 0) {
      this._timeUnitsPerPx = 1;
    } else {
      this._timeUnitsPerPx = window.duration / (pxSpan.delta);
    }
  }

  timeToPx(ts: time): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    const timeOffset = Number(ts - this._start.base) - this._start.offset;
    return this.pxSpan.start + timeOffset / this._timeUnitsPerPx;
  }

  hpTimeToPx(time: HighPrecisionTime): number {
    const timeOffset = time.sub(this._start).number;
    return this.pxSpan.start + timeOffset / this._timeUnitsPerPx;
  }

  // Convert pixels to a high precision time object, which can be futher
  // converted to other time formats.
  pxToHpTime(px: number): HighPrecisionTime {
    const timeOffset = (px - this.pxSpan.start) * this._timeUnitsPerPx;
    return this._start.addNumber(timeOffset);
  }

  durationToPx(dur: duration): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    return Number(dur) / this._timeUnitsPerPx;
  }

  pxDeltaToDuration(pxDelta: number): HighPrecisionTime {
    const time = pxDelta * this._timeUnitsPerPx;
    return HighPrecisionTime.fromNumber(time);
  }
}

export class PxSpan {
  static readonly ZERO = new PxSpan(0, 0);

  constructor(private _start: number, private _end: number) {
  }

  get start(): number {
    return this._start;
  }

  get end(): number {
    return this._end;
  }

  get delta(): number {
    return this._end - this._start;
  }
}
