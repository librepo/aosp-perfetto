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

import {
  createEmptyRecordConfig,
  validateRecordConfig,
  ValidationResult
} from './validate_config';

test('validateRecordConfig does not keep invalid keys', () => {
  const key = 'Invalid key';
  const config: ValidationResult =
      validateRecordConfig({[key]: 'Some random value'});

  expect((config.validConfig as object).hasOwnProperty(key)).toEqual(false);

  // Information about an extra key is available in validation result.
  expect(config.extraKeys.includes(key)).toEqual(true);
});

test('validateRecordConfig keeps provided values', () => {
  const value = 31337;
  const config: ValidationResult = validateRecordConfig({'durationMs': value});

  expect(config.validConfig.durationMs).toEqual(value);
});

test(
    'validateRecordConfig tracks invalid keys while using default values',
    () => {
      const config: ValidationResult = validateRecordConfig(
          {'durationMs': 'a string, this should not be a string'});
      const defaultConfig = createEmptyRecordConfig();

      expect(config.validConfig.durationMs).toEqual(defaultConfig.durationMs);
      expect(config.invalidKeys.includes('durationMs')).toEqual(true);
    });
