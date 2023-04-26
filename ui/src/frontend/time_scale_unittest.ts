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

import {HighPrecisionTime} from '../common/high_precision_time';

import {PxSpan, TimeScale} from './time_scale';

test('time scale to work', () => {
  const scale =
      new TimeScale(HighPrecisionTime.ZERO, 100, new PxSpan(200, 1000));

  expect(scale.tpTimeToPx(0n)).toEqual(200);
  expect(scale.tpTimeToPx(100n)).toEqual(1000);
  expect(scale.tpTimeToPx(50n)).toEqual(600);

  expect(scale.tpTimeToPx(200n)).toEqual(0);
  expect(scale.tpTimeToPx(1000n)).toEqual(100);
  expect(scale.tpTimeToPx(600n)).toEqual(50);

  // expect(scale.pxDeltaToDuration(400)).toEqual(50);
});


// test('time scale to be updatable', () => {
//   const scale = new TimeScale(new TimeSpan(0n, 100n), [100, 1000]);

//   expect(scale.timeToPx(0)).toEqual(100);

//   scale.setLimitsPx(200, 1000);
//   expect(scale.timeToPx(0)).toEqual(200);
//   expect(scale.timeToPx(100)).toEqual(1000);

//   scale.setTimeBounds(new TimeSpan(0n, 200n));
//   expect(scale.timeToPx(0)).toEqual(200);
//   expect(scale.timeToPx(100)).toEqual(600);
//   expect(scale.timeToPx(200)).toEqual(1000);
// });

// test('it zooms', () => {
//   const span = new TimeSpan(0n, 20n);
//   const scale = new TimeScale(span, [0, 100]);
//   const newSpan = computeZoom(scale, span, 0.5, 50);
//   expect(newSpan.startSec).toEqual(5);
//   expect(newSpan.endSec).toEqual(15);
// });

// test('it zooms an offset scale and span', () => {
//   const scale = new TimeScale(1000n, 0, 20, [200, 300]);
//   const newSpan = computeZoom(scale, span, 0.5, 250);
//   expect(newSpan.startSec).toEqual(1005);
//   expect(newSpan.endSec).toEqual(1015);
// });

// test('it clamps zoom in', () => {
//   const scale = new TimeScale(1000n, 0, 40, [200, 300]);
//   const newSpan = computeZoom(scale, span, 0.0000000001, 225);
//   expect((newSpan.endSec - newSpan.startSec) / 2 + newSpan.startSec)
//       .toBeCloseTo(1010);
//   expect(newSpan.endSec - newSpan.startSec).toBeCloseTo(1e-8);
// });
