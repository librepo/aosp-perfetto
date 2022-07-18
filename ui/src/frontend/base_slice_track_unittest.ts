// Copyright (C) 2022 The Android Open Source Project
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

import {GRAY_COLOR} from '../common/colorizer';

import {
  selectVisibleSlicesForTesting as selectVisibleSlices,
  WindowKey,
} from './base_slice_track';
import {Slice} from './slice';

function slice(startS: number, durationS: number): Slice {
  return {
    id: 42,
    startS,
    durationS,
    depth: 0,
    flags: 0,
    title: '',
    subTitle: '',
    baseColor: GRAY_COLOR,
    color: GRAY_COLOR,
  };
}

test('selectVisibleSlices', () => {
  expect(selectVisibleSlices([], 0, 100)).toEqual([]);
  expect(selectVisibleSlices([slice(10, 80)], 0, 100)).toEqual([slice(10, 80)]);
  expect(selectVisibleSlices([slice(0, 20)], 10, 100)).toEqual([slice(0, 20)]);
  expect(selectVisibleSlices([slice(0, 10)], 10, 100)).toEqual([slice(0, 10)]);
  expect(selectVisibleSlices([slice(100, 10)], 10, 100)).toEqual([slice(
      100, 10)]);
  expect(selectVisibleSlices([slice(10, 0)], 10, 100)).toEqual([slice(10, 0)]);
  expect(selectVisibleSlices([slice(100, 0)], 10, 100)).toEqual([slice(
      100, 0)]);
  expect(selectVisibleSlices([slice(0, 5)], 10, 90)).toEqual([]);
  expect(selectVisibleSlices([slice(95, 5)], 10, 90)).toEqual([]);
  expect(selectVisibleSlices([slice(0, 5), slice(95, 5)], 10, 90)).toEqual([]);
  expect(selectVisibleSlices(
             [
               slice(0, 5),
               slice(50, 0),
               slice(95, 5),
             ],
             10,
             90))
      .toEqual([
        slice(50, 0),
      ]);
  expect(selectVisibleSlices(
             [
               slice(0, 5),
               slice(1, 9),
               slice(6, 3),
             ],
             10,
             90))
      .toContainEqual(slice(1, 9));
  expect(selectVisibleSlices(
             [
               slice(0, 5),
               slice(1, 9),
               slice(6, 3),
               slice(50, 0),
             ],
             10,
             90))
      .toContainEqual(slice(1, 9));
  expect(selectVisibleSlices(
             [
               slice(85, 10),
               slice(100, 10),
             ],
             10,
             90))
      .toEqual([
        slice(85, 10),
      ]);
  expect(selectVisibleSlices(
             [
               slice(0, 100),
             ],
             10,
             90))
      .toEqual([
        slice(0, 100),
      ]);
  expect(selectVisibleSlices(
             [
               slice(0, 1),
               slice(1, 1),
               slice(2, 1),
               slice(3, 1),
               slice(4, 1),
               slice(5, 10),
               slice(6, 1),
               slice(7, 1),
               slice(8, 1),
               slice(9, 1),
             ],
             10,
             90))
      .toContainEqual(slice(5, 10));
});

test('windowKeys', () => {
  const k = new WindowKey(201, 302, 1, 123);
  const n = k.normalize();
  const n2 = n.normalize();
  expect(k.isNormalized()).toEqual(false);
  expect(n.isNormalized()).toEqual(true);
  expect(n2.isNormalized()).toEqual(true);
  expect(n).toEqual(n2);
  expect(n.startNs).toBeLessThanOrEqual(k.startNs);
  expect(n.endNs).toBeGreaterThanOrEqual(k.startNs);
  expect(n.bucketNs).toBeGreaterThanOrEqual(k.bucketNs);
  expect(Math.abs(n.windowSizePx - k.windowSizePx)).toBeLessThanOrEqual(200);
});
