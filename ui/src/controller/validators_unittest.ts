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

import {
  arrayOf,
  num,
  oneOf,
  record,
  RecordValidatedType,
  requiredStr,
  runValidator
} from './validators';

const colors = ['RED', 'GREEN', 'BLUE'] as const;

type Color = typeof colors[number];

const pointInternal = {
  id: requiredStr,
  color: oneOf<Color>(colors, 'RED'),
  x: num(),
  y: num(1),
};
const point = record(pointInternal);

type Point = RecordValidatedType<typeof pointInternal>;

const nested =
    record({deeply: record({nested: record({array: arrayOf(point)})})});

test('validator ensures presence of required fields', () => {
  let thrown = false;
  try {
    runValidator(point, {});
  } catch (e) {
    thrown = true;
    expect((e as Error).message).toEqual('id');
  }
  expect(thrown).toBeTruthy();
});

test('validator ensures correct type of required fields', () => {
  let thrown = false;
  try {
    runValidator(point, {id: 0});
  } catch (e) {
    thrown = true;
    expect((e as Error).message).toEqual('id');
  }
  expect(thrown).toBeTruthy();
});

test('validator fills default values', () => {
  const p: Point = runValidator(point, {id: 'test'}).result;

  expect(p.color).toEqual('RED');
  expect(p.x).toEqual(0);
  expect(p.y).toEqual(1);
});

test('validator uses provided values', () => {
  const p: Point =
      runValidator(point, {id: 'test', x: 100, y: 200, color: 'GREEN'}).result;

  expect(p.color).toEqual('GREEN');
  expect(p.x).toEqual(100);
  expect(p.y).toEqual(200);
});

test('validator keeps information about extra and invalid keys', () => {
  const result = runValidator(
      point,
      {id: 'test', x: 'should not be a string', extra: 'should not be here'});

  expect(result.extraKeys).toContain('extra');
  expect(result.invalidKeys).toContain('x');
});

test('validator correctly keeps track of path when reporting keys', () => {
  const result = runValidator(nested, {
    extra1: 0,
    deeply: {
      extra2: 1,
      nested: {
        array: [
          {id: 'point1', x: 'should not be a string'},
          {id: 'point2', extra3: 'should not be here'}
        ]
      }
    }
  });

  expect(result.extraKeys).toContain('extra1');
  expect(result.extraKeys).toContain('deeply.extra2');
  expect(result.extraKeys).toContain('deeply.nested.array[1].extra3');
  expect(result.invalidKeys).toContain('deeply.nested.array[0].x');
});
