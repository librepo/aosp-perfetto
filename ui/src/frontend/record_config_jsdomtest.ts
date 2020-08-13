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
import {RecordConfigStore} from './record_config';

const randomList = [
  '7tx65g', '3macb',  '7xnjtbm', 'f5wzui',  'ss6crt',  'iul7sq', 'a1cedh',
  'm1nzva', '8zafrd', 'i31a4p',  'fjxz4',   'zbsxgt',  '85uiqt', 'zfn8l',
  'slh92',  'a0t1zf', '0tec0l',  'h75v8',   '3ufq',    'opm2wk', 'atb9tn',
  'ybk5am', 'wq616',  'is0mc',   '387v5',   'cnz6v',   'oq94wk', 'pamy9gv',
  'nwoyds', 'gc979q', '1klskh',  'sr9wrs',  's7yte',   'si58wm', '8xa759',
  '0vzyth', 'iayw8n', 'y9n2c',   'r0m31s',  'hhig9b',  '2sxitu', '9rtlln',
  'bdpha5', 'fsk3as', 'n4c2b',   '5p2mbs',  'vogfcp',  'gbe4qj', '5wcmhb',
  'pl9snk', '1ks0gs', 'w6rsgm',  'xyq1tf',  'tj4s3a',  'amdv4',  'rvry1b',
  '8bxjj',  'dvl63',  'x09sdn',  '4jzow',   '35pkqq',  'roy8sb', '2u3r9m',
  'aofwz',  'v6xw7g', 'judnqs',  'ask17',   'ivysasr', 'l836bw', 'dl6wdv',
  'o5e1r',  'z1j88a', 'hgjim',   '72ggvo',  '0zcpar',  '7sajlg', 'ppsqk8',
  'oay02n', 'z6o18t', 'szbxd8',  'gu8zmf',  '5giyee',  'xaql5',  '0byp9c',
  'pwehb',  'xdcdys', 'srj5zm',  'r2h3tj3', 'fpzsa',   'gb5ilc', '40sgv9',
  'tbpr5j', 'oebx2',  '4lwfka',  'idnd4t',  'kb4pxo',  '2p57ac', 'k01kuo',
  'dwdhw',  'zyzeh'
];

test('validateConfig test valid keys config', () => {
  const config: RecordConfig = createEmptyRecordConfig();
  const validationResult = RecordConfigStore.validateConfig(config);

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
  const validationResult = RecordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }
});

test('validateConfig test some valid key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  let counter = 0;
  for (const key of Object.keys(config)) {
    if (counter % 2 === 0) {
      delete config[key];
    }
    counter++;
  }
  const validationResult = RecordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }
});

test('validateConfig test some invalid key config', () => {
  const emptyRecord: RecordConfig = createEmptyRecordConfig();
  const config: RecordConfig = createEmptyRecordConfig();
  const addedKeys = [];
  let counter = 0;
  for (const key of Object.keys(config)) {
    if (counter % 2 === 1) {
      delete config[key];

      const newKey = randomList[counter];
      config[newKey] = true;
      addedKeys.push(newKey);
    }
    counter++;
  }
  const validationResult = RecordConfigStore.validateConfig(config);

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
  let counter = 0;
  for (const key of Object.keys(config)) {
    delete config[key];

    const newKey = randomList[counter++];
    config[newKey] = true;
    addedKeys.push(newKey);
  }
  const validationResult = RecordConfigStore.validateConfig(config);

  expect('errorMessage' in validationResult).toEqual(true);

  for (const key of Object.keys(emptyRecord)) {
    expect(key in validationResult.config).toEqual(true);
  }

  for (let i = 0; i < addedKeys.length; ++i) {
    expect(addedKeys[i] in validationResult.config).toEqual(false);
  }
});