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

import {splitIfTooBig} from './flamegraph';

test('textGoingToMultipleLines', () => {
  const text = 'Dummy text to go to multiple lines.';

  const resultText: string[] = [];
  const lineWidth = splitIfTooBig(text, 7 + 32, resultText, text.length);

  expect(resultText)
      .toEqual(['Dummy t', 'ext to ', 'go to m', 'ultiple', ' lines.']);
  expect(lineWidth).toEqual(7);
});

test('emptyText', () => {
  const text = '';

  const resultText: string[] = [];
  const lineWidth = splitIfTooBig(text, 10, resultText, 5);

  expect(resultText).toEqual([]);
  expect(lineWidth).toEqual(5);
});

test('textEnoughForOneLine', () => {
  const text = 'Dummy text to go to one lines.';

  const resultText: string[] = [];
  const lineWidth =
      splitIfTooBig(text, text.length + 32, resultText, text.length);

  expect(resultText).toEqual([text]);
  expect(lineWidth).toEqual(text.length);
});

test('textGoingToTwoLines', () => {
  const text = 'Dummy text to go to two lines.';

  const resultText: string[] = [];
  const lineWidth =
      splitIfTooBig(text, text.length / 2 + 32, resultText, text.length);

  expect(resultText).toEqual(['Dummy text to g', 'o to two lines.']);
  expect(lineWidth).toEqual(text.length / 2);
});
