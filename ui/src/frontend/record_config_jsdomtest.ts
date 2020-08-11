// Copyright (C) 2020 The Android Open Source Project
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

import {createEmptyRecordConfig, RecordConfig} from '../common/state';
import {recordConfigStore} from './record_config';

test('validateConfig test valid keys config', () => {
  const config: RecordConfig = createEmptyRecordConfig();
  const validationResult = recordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(false);

  for (const key of Object.keys(validationResult.config)) {
    expect(key in config).toEqual(true);
  }
});

test('validateConfig test no key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  for (const key of Object.keys(config)) {
    delete config[key];
  }
  const validationResult = recordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }
});

test('validateConfig test some valid key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  for (const key of Object.keys(config)) {
    if (Math.random() > 0.5) {
      delete config[key];
    }
  }
  const validationResult = recordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }
});

test('validateConfig test some invalid key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  const addedKeys = [];
  for (const key of Object.keys(config)) {
    if (Math.random() > 0.5) {
      delete config[key];

      const newKey = Math.random().toString(36).substring(7);
      config[newKey] = true;
      addedKeys.push(newKey);
    }
  }
  const validationResult = recordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }

  for (let i = 0; i < addedKeys.length; ++i) {
    expect(addedKeys[i] in validationResult.config).toEqual(false);
  }
});

test('validateConfig test only invalid key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  const addedKeys = [];
  for (const key of Object.keys(config)) {
    delete config[key];

    const newKey = Math.random().toString(36).substring(7);
    config[newKey] = true;
    addedKeys.push(newKey);
  }
  const validationResult = recordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }

  for (let i = 0; i < addedKeys.length; ++i) {
    expect(addedKeys[i] in validationResult.config).toEqual(false);
  }
});