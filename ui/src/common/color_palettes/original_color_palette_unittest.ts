// Copyright (C) 2019 The Android Open Source Project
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

import {originalColors} from './original_color_palette';

const palette = originalColors;

const PROCESS_A_THREAD_A = {
  tid: 100,
  pid: 100,
};

const PROCESS_A_THREAD_B = {
  tid: 101,
  pid: 100,
};

const PROCESS_B_THREAD_A = {
  tid: 200,
  pid: 200,
};

const PROCESS_UNK_THREAD_A = {
  tid: 42,
};

const PROCESS_UNK_THREAD_B = {
  tid: 42,
};

test('it gives threads colors by pid if present', () => {
  const colorAA = palette.colorForThread(PROCESS_A_THREAD_A);
  const colorAB = palette.colorForThread(PROCESS_A_THREAD_B);
  const colorBA = palette.colorForThread(PROCESS_B_THREAD_A);
  expect(colorAA).toEqual(colorAB);
  expect(colorAA).not.toEqual(colorBA);
});

test('it gives threads colors by tid if pid missing', () => {
  const colorUnkA = palette.colorForThread(PROCESS_UNK_THREAD_A);
  const colorUnkB = palette.colorForThread(PROCESS_UNK_THREAD_B);
  expect(colorUnkA).toEqual(colorUnkB);
});

test('it doesn\'t copy colors', () => {
  const a = palette.colorForThread(PROCESS_A_THREAD_A);
  const b = palette.colorForThread(PROCESS_A_THREAD_A);
  expect(a).toBe(b);
});

test('it gives different cpus different hues', () => {
  expect(palette.colorForCpu(0)).not.toEqual(palette.colorForCpu(1));
});
