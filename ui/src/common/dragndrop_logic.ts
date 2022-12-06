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

import {assertTrue} from '../base/logging';

export type DropDirection = 'left'|'right';

export interface Interval {
  from: number;
  to: number;
}

/*
 * When a drag'n'drop is performed in a linear sequence, the resulting reordered
 * array will consist of several contiguous subarrays of the original glued
 * together.
 *
 * This function implements the computation of these intervals.
 *
 * The drag'n'drop operation performed is as follows: in the sequence with given
 * length, the element with index `dragFrom` is dropped on the `direction` to
 * the element `dragTo`.
 */
export function computeIntervals(
    length: number, dragFrom: number, dragTo: number, direction: DropDirection):
    Interval[] {
  assertTrue(dragFrom !== dragTo);

  if (dragTo < dragFrom) {
    const prefixLen = direction == 'left' ? dragTo : dragTo + 1;
    return [
      // First goes unchanged prefix.
      {from: 0, to: prefixLen},
      // Then goes dragged element.
      {from: dragFrom, to: dragFrom + 1},
      // Then goes suffix up to dragged element (which has already been moved).
      {from: prefixLen, to: dragFrom},
      // Then the rest of an array.
      {from: dragFrom + 1, to: length},
    ];
  }

  // Other case: dragTo > dragFrom
  const prefixLen = direction == 'left' ? dragTo : dragTo + 1;
  return [
    {from: 0, to: dragFrom},
    {from: dragFrom + 1, to: prefixLen},
    {from: dragFrom, to: dragFrom + 1},
    {from: prefixLen, to: length},
  ];
}

/*
 * For a reordering operation, described as an array of intervals, translate an
 * old index in an array into a new index.
 */
export function translateIndex(
    intervals: Interval[], oldIndex: number): number {
  let prefixLength = 0;
  for (const interval of intervals) {
    if (interval.from <= oldIndex && oldIndex < interval.to) {
      return prefixLength + oldIndex - interval.from;
    }
    prefixLength += interval.to - interval.from;
  }

  throw new Error('oldIndex not found!');
}

export function performReordering<T>(intervals: Interval[], arr: T[]): T[] {
  const result: T[] = [];

  for (const interval of intervals) {
    result.push(...arr.slice(interval.from, interval.to));
  }

  return result;
}

/*
// Move element at `from` index to `direction` of `to` element.
// Implements logic for reordering table columns via drag'n'drop.
function moveElement<T>(
  array: Draft<T[]>, from: number, to: number, direction: DropDirection) {
  // New location of the "to" element: would be shifted by minus one if "from"
  // element comes before it.
  const newTo = to - ((from < to) ? 1 : 0);

  // The resulting index where the "from" element has to be spliced in to.
  const insertionPoint = newTo + ((direction === 'right') ? 1 : 0);

  const fromElement = array[from];
  array.splice(from, 1);
  array.splice(insertionPoint, 0, fromElement);
}
*/
